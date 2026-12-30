#include "scene/car_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include <stdexcept>

#include "assets/car_livery.h"
#include "assets/chunk.h"
#include "assets/solid_markers.h"
#include "assets/texture_flags.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "gfx/car_environment.h"
#include "gfx/car_mesh.h"
#include "gfx/car_skin.h"
#include "gfx/draw_helpers.h"
#include "gfx/texture_cache.h"
#include "physics/ground.h"
#include "platform/os.h"
#include "scene/car_brakes.h"
#include "scene/car_paint_skin.h"

namespace nfsu {
namespace {

// Materialhashes, die Render 0x56dc30 je Auto ersetzt (Caliko06 car_assets.md Abschnitt 3, Schritt 2).
constexpr uint32_t kCarSkinMaterial = 0xd6d6080a;     // "CARSKIN" -> Lack aus Slot 30
constexpr uint32_t kWindshieldMaterial = 0x471a1dca;  // "WINDSHIELD" -> Tönung aus Slot 115
// Teilefarben (CarRenderInfo 0x56a130, Render 0x56dc30): Endrohr aus Slot 40, Felgen aus Slot 41.
constexpr uint32_t kExhaustTipMaterial = 0x3b3a1f8d;                        // "EXHAUST_TIP"
constexpr uint32_t kRimMaterials[] = {0x22719fa9, 0xfd102a92, 0x12049251};  // MAGSILVER, MAGCHROME, MAGGUNMETAL

// Rad: Render 0x56dc30 skaliert das Rad-Solid in y mit Breite / 0.184 (Speed.exe 0x6f1ccc) und verschiebt es um
// -Breite * 0.5 (0x6f1cc8); die Radmitte liegt bei Spur - Vorzeichen * Breite / 2 (Disassembly ab 0x56f945,
// Spur aus FUN_0056c250, Breite aus CarTypeInfo+0x134).
constexpr float kWheelHalf = 0.5f;

// 0x40fae0: SpecularPower = [0x7070d4] * Material+0x58.
constexpr float kSpecularPowerScale = 1.1f;

// Schatten (Render 0x56dc30 ab 0x56eb0f, nur mit Option [0x700e7c]): 4x4-Gitter über den Hüllquader, Kanten mal
// (Frontend x 1.115 [0x6b5dc0], y 1.0 [0x6b5dbc]; Rennen x und y 1.05 [0x6b5db8], [0x6b5db4]) mal (0.75 [0x6b5d88] *
// h + 1), UV in Dritteln ([0x6cca58]), Farbe 0x808080, Alpha klemm(oben.z) * (1 - h) * (Frontend 0x5c, sonst 0x72).
// Höhe: Frontend fest [0x6f1ad4] = 0.02, Rennen Boden + [0x6b5dcc] = 0.04; die vier inneren Punkte
// (((i >> 1) ^ i) & 5) == 5 je + [0x6b5dc8] = 0.08.
constexpr float kShadowScaleXFrontEnd = 1.115f, kShadowScaleYFrontEnd = 1.0f;
constexpr float kShadowScaleXInGame = 1.05f, kShadowScaleYInGame = 1.05f;
constexpr float kShadowHeightGrowth = 0.75f;
constexpr float kShadowFadeHeight = 3.0f;  // m above the ground until the shadow is gone (0x6b5d80 = 0 to 0x6b5d84)
constexpr float kShadowRestSlack = 0.02f;  // m, own choice: springs and rounding of a car that stands on its wheels
constexpr float kShadowFloorFrontEnd = 0.02f, kShadowLiftInGame = 0.04f, kShadowInnerLift = 0.08f;
constexpr int kShadowAlphaFrontEnd = 0x5c, kShadowAlphaInGame = 0x72;
// High-quality outline shadow (Car Shadow level 2): SHADOWRAMP in GLOBALB.BUN, a 128x8 gradient from opaque at u=0
// to nearly clear at u=1, faded outwards over [0x6b5e08] = 0.333 m around the car's footprint.
constexpr float kShadowRampWidth = 0.333f;
constexpr uint32_t kShadowRampHash = string_hash("SHADOWRAMP");
// Hüllquader 0x56a130: Kanten um [0x6cc7b8] = 0.1 nach außen.
constexpr float kBoundsMargin = 0.1f;

// Aufkleberslots: 19 Haube, ab 22 Türen und Seitenteile, ab 26 deren Breitbaufassungen (Namen Speed.exe 0x6f0970).
constexpr int kFirstDecalSlot = 19, kFirstDoorDecalSlot = 22, kFirstWideDecalSlot = 26;

// Pseudo-Autos der geteilten Teile (Autohash der Records = bStringHash des Ordnernamens unter Cars/).
const char* const kSharedPartDirs[] = {"WHEELS", "PLATES", "BRAKES", "EXHAUST"};

// Marker, an denen 0x56a130 Teile anhängt.
constexpr uint32_t kExhaustMarkers[] = {marker_hash::Exhaust,      marker_hash::LeftExhaust,
                                        marker_hash::RightExhaust, marker_hash::CentreExhaust,
                                        marker_hash::ExhaustLeft,  marker_hash::ExhaustRight};
constexpr uint32_t kPlateMarkers[] = {marker_hash::RearLicensePlate, marker_hash::LicensePlateRear};

// 2D-Hülle (Andrew, gegen den Uhrzeigersinn) für den Umriss des hochwertigen Schattens.
std::vector<Vec3> convex_hull_xy(std::vector<Vec3> p) {
    std::sort(p.begin(), p.end(), [](const Vec3& a, const Vec3& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    p.erase(std::unique(p.begin(), p.end(), [](const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y; }),
            p.end());
    if (p.size() < 3) return p;
    const auto cross = [](const Vec3& o, const Vec3& a, const Vec3& b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };
    std::vector<Vec3> h(2 * p.size());
    size_t k = 0;
    for (const Vec3& v : p) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], v) <= 0.0f) --k;
        h[k++] = v;
    }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; --i) {
        const Vec3& v = p[i - 1];
        while (k >= t && cross(h[k - 2], h[k - 1], v) <= 0.0f) --k;
        h[k++] = v;
    }
    h.resize(k - 1);
    return h;
}

Mat4 scaling(float x, float y, float z) {
    Mat4 m = Mat4::identity();
    m.m[0][0] = x;
    m.m[1][1] = y;
    m.m[2][2] = z;
    return m;
}

Mat4 translation(Vec3 t) {
    Mat4 m = Mat4::identity();
    m.m[3][0] = t.x;
    m.m[3][1] = t.y;
    m.m[3][2] = t.z;
    return m;
}

// 180 Grad um z (keine Spiegelung, die Wicklung bleibt erhalten).
Mat4 turn_around_z() {
    return scaling(-1, -1, 1);
}

// Drehung vor einer Markermatrix: Render 0x56dc30 multipliziert FUN_0040ba40 (Drehung um y, Zeilen (c,0,-s),
// (0,1,0), (s,0,c)) mit der Markermatrix. Den Winkel liefert FUN_00564b10, er ist hier nicht gelesen. Aus den Daten
// erschlossen: das Auspuff-Solid hat die Öffnung bei x = 0 und das Rohr in +x, der Marker zeigt mit z nach hinten,
// also muss +x auf -z fallen: c = 0, s = 1 (Annahme, im Bild geprüft).
Mat4 marker_basis() {
    Mat4 m;
    m.m[0][2] = -1;
    m.m[1][1] = 1;
    m.m[2][0] = 1;
    m.m[3][3] = 1;
    return m;
}

Vec3 transform_point(Vec3 p, const Mat4& m) {
    return {p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0],
            p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1],
            p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2]};
}

// Reine Drehung mit Verschiebung: Zeilen normiert (Räder sind in y skaliert). Für Lichtaufbau und LocalEyePos.
Mat4 rigid(const Mat4& m) {
    Mat4 r = m;
    for (int i = 0; i < 3; ++i) {
        const Vec3 row = normalize(Vec3{m.m[i][0], m.m[i][1], m.m[i][2]});
        r.m[i][0] = row.x;
        r.m[i][1] = row.y;
        r.m[i][2] = row.z;
    }
    return r;
}

// Eine Quelle von Solids: GEOMETRY.BIN und TEXTURES.BIN eines Ordners unter Cars/.
struct PartSource {
    std::string dir;
    std::vector<Solid> solids;
    std::unordered_map<uint32_t, size_t> by_hash;
    std::unordered_map<uint32_t, std::vector<SolidMarker>> markers;
    std::vector<TextureImage> textures;
    std::unordered_map<uint32_t, TextureAlpha> alpha;

    static PartSource load(const std::string& dir) {
        PartSource s;
        s.dir = dir;
        const ChunkFile geometry = ChunkFile::load(path_join(dir, "GEOMETRY.BIN"));
        s.solids = load_solids(geometry);
        for (size_t i = 0; i < s.solids.size(); ++i) s.by_hash.emplace(s.solids[i].hash, i);
        s.markers = load_solid_markers(geometry);
        const std::string tex = path_join(dir, "TEXTURES.BIN");
        if (file_exists(tex)) {
            const ChunkFile pack = ChunkFile::load(tex);
            s.textures = load_texture_packs(pack);
            s.alpha = load_texture_alpha(pack);
        }
        return s;
    }

    const Solid* find(uint32_t hash) const {
        auto it = by_hash.find(hash);
        return it != by_hash.end() ? &solids[it->second] : nullptr;
    }
};

const TextureImage* find_texture(const std::vector<TextureImage>& list, uint32_t hash) {
    for (const TextureImage& t : list)
        if (t.hash == hash) return &t;
    return nullptr;
}

void copy4(float dst[4], Vec3 v, float w) {
    dst[0] = v.x;
    dst[1] = v.y;
    dst[2] = v.z;
    dst[3] = w;
}

class Builder {
public:
    Builder(const CarCatalog& catalog, const std::string& car, const CarOptions& options)
        : catalog_(catalog), info_(catalog.car(car)), options_(options) {
        if (options.lod < 0 || options.lod > 3) throw std::out_of_range("CarOptions::lod muss 0..3 sein");
        out_.car = info_.name;
        out_.traffic = info_.is_traffic();
        out_.ground_offset = info_.ground_offset();
        sources_.emplace(info_.hash(), PartSource::load(cars_dir(info_.name)));
    }

    CarAssembly build() {
        choose_parts();
        build_texture_remap();
        build_material_remap();
        place_body_parts();
        place_wheels();
        place_at_markers(CarSlot::Exhaust, kExhaustMarkers, std::size(kExhaustMarkers));
        place_at_markers(CarSlot::LicensePlate, kPlateMarkers, std::size(kPlateMarkers));
        compute_bounds();
        find_breakable_parts();
        collect_textures();
        // 0x56a130: "%s_SHADOWFE" im Frontend (Spielzustand 3), sonst "%s_SHADOWIG".
        out_.shadow_texture = string_hash(info_.name + "_SHADOWIG");
        out_.shadow_texture_front_end = string_hash(info_.name + "_SHADOWFE");
        build_neon();
        return std::move(out_);
    }

private:
    std::string cars_dir(const std::string& name) const {
        return path_join(path_join(catalog_.data_dir(), "Cars"), name);
    }

    // Ordner, in dem die Solids eines Teils liegen: das Auto selbst oder WHEELS/PLATES/BRAKES.
    const PartSource* source_for(const CarPart& part) {
        auto it = sources_.find(part.car_hash);
        if (it != sources_.end()) return &it->second;
        for (const char* dir : kSharedPartDirs) {
            if (string_hash(dir) != part.car_hash) continue;
            const std::string path = cars_dir(dir);
            if (!file_exists(path_join(path, "GEOMETRY.BIN"))) return nullptr;
            return &sources_.emplace(part.car_hash, PartSource::load(path)).first->second;
        }
        return nullptr;
    }

    void choose_parts() {
        const CarPartDatabase& db = catalog_.parts();
        const uint32_t car_hash = info_.hash();
        for (int s = 0; s < kGeometrySlotCount; ++s) slots_[s] = db.stock_part(car_hash, static_cast<CarSlot>(s));
        for (const CarPart* p : db.parts_for(string_hash("BRAKES"), CarSlot::Brake))
            if (p->level == options_.brake_level) slots_[static_cast<int>(CarSlot::Brake)] = p;
        // Engine bay (slot 12): the visual part of the fitted engine level.
        if (!info_.is_traffic() && options_.engine_level > 0) {
            const CarPart* chosen = nullptr;
            for (const CarPart* p : db.parts_for(car_hash, CarSlot::Engine))
                if (p->level == options_.engine_level && (!chosen || p->sub < chosen->sub)) chosen = p;
            if (chosen) slots_[static_cast<int>(CarSlot::Engine)] = chosen;
        }
        // Kennzeichen: Serienteil des Pseudo-Autos PLATES (Annahme: Tuner tragen es serienmäßig). Verkehrsautos haben
        // keinen Kennzeichenmarker und bekommen keins.
        const int plate = static_cast<int>(CarSlot::LicensePlate);
        if (!slots_[plate] && !info_.is_traffic())
            slots_[plate] = db.stock_part(string_hash("PLATES"), CarSlot::LicensePlate);
        if (!options_.rim.empty()) {
            // Felgen heißen im Stringpool nicht eindeutig ("BBS CH 17" gibt es je Außenradius), ihre Solids schon.
            const uint32_t want = string_hash(options_.rim + "_A");
            const CarPart* rim = nullptr;
            for (const CarPart& p : db.parts())
                if (p.slot == static_cast<uint8_t>(CarSlot::Wheel) && p.lod_solids[0] == want) rim = &p;
            if (!rim) throw std::runtime_error("Felge '" + options_.rim + "' nicht in der Teile-Datenbank");
            slots_[static_cast<int>(CarSlot::Wheel)] = rim;
        }
        if (!info_.is_traffic()) {
            paint_ = db.find_by_name(CarSlot::BasePaint, options_.paint);
            if (!paint_) throw std::runtime_error("Lack '" + options_.paint + "' nicht in der Teile-Datenbank");
        }
        apply_preset_parts();
        if (paint_) vinyls_ = car_vinyl_layers(db, info_.name, options_.parts);
        std::array<const CarPart*, kDecalZones> zones{};
        for (int z = 0; z < kDecalZones; ++z) zones[z] = slots_[kFirstDecalSlot + z];
        decals_ = car_decal_textures(db, zones, slots_[static_cast<int>(CarSlot::Hood)] != nullptr, options_.parts);
    }

    // Preset-Teile einsetzen: das Teil dieses Autos mit dem Hash, sonst das eines gemeinsamen Ordners.
    // Beim Lack gilt auch ein Fehlschlag: ApplyToRide 0x4b26f0 schreibt in Slot 30 das Suchergebnis (0x4b2a2e..
    // 0x4b2a5d), bei einem Hash ohne Teil also 0. Zwölf Presets sind so unlackiert (#3505).
    void apply_preset_parts() {
        const uint32_t car_hash = info_.hash();
        for (const auto& [slot, hash] : options_.parts) {
            const bool paint = slot == static_cast<uint8_t>(CarSlot::BasePaint);
            const bool tint = slot == static_cast<uint8_t>(CarSlot::WindowTint);
            const bool neon = slot == static_cast<uint8_t>(CarSlot::Neon);
            const int colour = slot - static_cast<int>(CarSlot::PaintEngine);
            if (colour >= 0 && colour < kPartColours) {
                for (const CarPart& p : catalog_.parts().parts())
                    if (p.slot == static_cast<uint8_t>(CarSlot::BasePaint) && p.part_hash == hash) {
                        colours_[colour] = &p;
                        break;
                    }
                continue;
            }
            if (!paint && !tint && !neon && slot >= kGeometrySlotCount) continue;
            const CarPart* found = nullptr;
            for (const CarPart& p : catalog_.parts().parts()) {
                if (p.slot != slot || p.part_hash != hash) continue;
                if (!found || p.car_hash == car_hash) found = &p;
                if (p.car_hash == car_hash) break;
            }
            if (paint)
                paint_ = found;
            else if (tint)
                tint_ = found;
            else if (neon)
                neon_ = found;
            else if (found)
                slots_[slot] = found;
        }
    }

    // 0x56a130 (0x56ac70..0x56af5c): Textur "<AUTO>_NEON" und die acht Werte des Neonteils.
    void build_neon() {
        if (!neon_ || neon_->level == 0) return;
        const uint32_t texture = string_hash(info_.name + "_NEON");
        if (!texture_known(texture)) {
            out_.problems.push_back(info_.name + "_NEON fehlt");
            return;
        }
        out_.neon.texture = texture;
        out_.neon.additive = texture_alpha(texture).blend == 2;
        const char* const names[4] = {"RED", "GREEN", "BLUE", "ALPHA"};
        for (int i = 0; i < 4; ++i) {
            out_.neon.colour[i] = int(neon_->attribute_or(string_hash(names[i]), 0) & 0xff);
            out_.neon.colour2[i] = int(neon_->attribute_or(string_hash(std::string(names[i]) + "2"), 0) & 0xff);
        }
    }

    void remap(uint32_t from, uint32_t to) { texture_remap_[from] = to; }

    void build_texture_remap() {
        const std::string car = info_.name;
        // Lackhaut je Auto und Lack unter eigenem Hash, damit zwei gleiche Autos mit verschiedenem Lack sich nicht
        // gegenseitig umfärben (der TextureCache überschreibt gleiche Hashes).
        if (paint_) {
            // Breitbau (andere Türlinie) und Vinyls samt Farben gehören in den Namen: sonst teilen sich zwei Gegner mit
            // gleichem Auto und Lack eine Haut.
            const std::string line = door_line();
            skin_name_ = car + "_SKIN1_" + paint_->name +
                         (line == "_DOORLINE_WIDEBODY" ? "_WIDE"
                          : line == "_DOORLINE_KIT"    ? "_KIT"
                                                       : "");
            for (const CarVinylLayer& v : vinyls_) {
                skin_name_ += "_" + v.texture;
                for (const CarPart* c : v.colours) skin_name_ += "_" + std::to_string(c ? c->part_hash : 0);
            }
            for (int c = 0; c < kPartColours - 1; ++c)
                if (colours_[c]) skin_name_ += "_C" + std::to_string(c) + "_" + std::to_string(colours_[c]->part_hash);
            remap(string_hash(car + "_SKIN1"), string_hash(skin_name_));
        } else if (!info_.is_traffic()) {
            // Tuner ohne Lackteil: die Haut ist auch dann die Puffertextur des Autos, DUMMY_SKIN<n> aus
            // Cars/TEXTURES.BIN (RideInfo+0x444, gesetzt in 0x4ac184; Ersatz in 0x580c37..0x580c73), aber
            // CompositeSkin kehrt ohne Slot 30 um (0x5a9d27..0x5a9d34). Gezeigt wird der Inhalt aus der Datei,
            // schwarz; DUMMY_SKIN1..4 sehen gleich aus.
            remap(string_hash(car + "_SKIN1"), string_hash("DUMMY_SKIN1"));
        }
        if (info_.is_traffic() && options_.traffic_skin > 1)
            remap(string_hash(car + "_SKIN1"), string_hash(car + "_SKIN" + std::to_string(options_.traffic_skin)));
        // Motorteile: GLOBAL_SKIN1 bekommt dieselbe Haut wie <AUTO>_SKIN1 (0x580c67..0x580c73, Eintrag 0x56a6bd).
        remap(string_hash("GLOBAL_SKIN1"), mapped_texture(string_hash(car + "_SKIN1")));
        remap_wheel_texture();
        // Fahrerfigur: 0x56a130 setzt für DRIVER den Wert DRIVER_MALE.
        remap(string_hash("DRIVER"), string_hash("DRIVER_MALE"));

        // Lichter (GetUsedCarTextureInfo 0x580b00): Basis = TEXTURE_NAME des Licht-Teils, sonst "<AUTO>_HEADLIGHT".
        // Schlüssel und Werte sind die Basis mit angehängtem Suffix (Hash läuft mit der Basis als Startwert weiter).
        const CarPart* head = slots_[static_cast<int>(CarSlot::Headlight)];
        const CarPart* brake = slots_[static_cast<int>(CarSlot::Brakelight)];
        const uint32_t hl = head ? head->attribute_or(car_attr::TextureName, string_hash(car + "_HEADLIGHT"))
                                 : string_hash(car + "_HEADLIGHT");
        const uint32_t bl = brake ? brake->attribute_or(car_attr::TextureName, string_hash(car + "_BRAKELIGHT"))
                                  : string_hash(car + "_BRAKELIGHT");
        auto sfx = [](uint32_t base, const char* suffix) { return string_hash(suffix, base); };
        // FUN_0056cae0: Scheinwerfer immer _ON, Rücklichter links/rechts _OFF oder beim Bremsen _ON, Mitte immer _OFF.
        for (const char* side : {"_LEFT", "_RIGHT"}) remap(sfx(hl, side), sfx(hl, "_ON"));
        for (const char* side : {"_GLASS_LEFT", "_GLASS_RIGHT"}) remap(sfx(hl, side), sfx(hl, "_GLASS_ON"));
        const char* brake_state = options_.brake_lights ? "_ON" : "_OFF";
        const char* brake_glass = options_.brake_lights ? "_GLASS_ON" : "_GLASS_OFF";
        remap(sfx(bl, "_LEFT"), sfx(bl, brake_state));
        remap(sfx(bl, "_RIGHT"), sfx(bl, brake_state));
        remap(sfx(bl, "_CENTRE"), sfx(bl, "_OFF"));
        remap(sfx(bl, "_GLASS_LEFT"), sfx(bl, brake_glass));
        remap(sfx(bl, "_GLASS_RIGHT"), sfx(bl, brake_glass));
        remap(sfx(bl, "_GLASS_CENTRE"), sfx(bl, "_GLASS_OFF"));
    }

    // Felgenfarbe: eigene Radtextur "<TEXTURE_NAME>_WHEEL" in der Farbe aus Slot 41.
    void remap_wheel_texture() {
        const CarPart* rim = colours_[kRimColour];
        const CarPart* wheel = slots_[static_cast<int>(CarSlot::Wheel)];
        uint32_t base = 0;
        if (!rim || !wheel || !wheel->attribute(car_attr::TextureName, base)) return;
        const PartSource* src = source_for(*wheel);
        if (!src) return;
        const uint32_t texture = string_hash("_WHEEL", base);
        const TextureImage* image = find_texture(src->textures, texture);
        const TextureImage* mask = find_texture(src->textures, string_hash("_WHEEL_INNER_MASK", base));
        if (!image || !mask) return;
        const std::string name = info_.name + "_RIM_" + std::to_string(base) + "_" + std::to_string(rim->part_hash);
        wheel_skin_ = composite_wheel_texture(name, *image, *mask, car_part_argb(*rim));
        if (wheel_skin_.pixels.empty()) return;
        wheel_skin_.hash = string_hash(name);
        const auto alpha = src->alpha.find(texture);
        if (alpha != src->alpha.end()) wheel_alpha_ = alpha->second;
        remap(texture, wheel_skin_.hash);
    }

    // Material eines Farbteils; das Spiel nimmt es nur an Teilen über Serie (0x56a130, 0x56b4f5..).
    uint32_t colour_material(int colour, CarSlot slot) const {
        const CarPart* paint = colours_[colour];
        const CarPart* part = slots_[static_cast<int>(slot)];
        if (!paint || !part || part->level == 0) return 0;
        return paint->attribute_or(car_attr::Material, 0);
    }

    uint32_t part_material(uint32_t material, CarSlot slot) const {
        uint32_t replaced = 0;
        if (slot == CarSlot::Spoiler && material == kCarSkinMaterial) {
            replaced = colour_material(kSpoilerColour, slot);
        } else if (slot == CarSlot::Exhaust && material == kExhaustTipMaterial) {
            replaced = colour_material(kExhaustColour, slot);
        } else if (slot == CarSlot::Brake && is_caliper_material(material)) {
            replaced = colour_material(kBrakeColour, slot);
        } else if (slot == CarSlot::Wheel &&
                   std::find(std::begin(kRimMaterials), std::end(kRimMaterials), material) != std::end(kRimMaterials)) {
            replaced = colour_material(kRimColour, slot);
        }
        if (replaced) return replaced;
        auto it = material_remap_.find(material);
        return it != material_remap_.end() ? it->second : material;
    }

    void build_material_remap() {
        if (!info_.is_traffic()) {
            // CarRenderInfo 0x56a130 (0x56b4f5..0x56b568): ohne Lackteil oder ohne Materialattribut bleibt der
            // Suchhash 0, die Suche in der Materialliste scheitert und es gilt das Vorgabematerial hinter 0x6f3df0,
            // der Record "DEFAULT". So sehen die Presets <AUTO>_BASE aus: ihr Lackteil ist eine Vinylfarbe
            // VINYL_L*_COLOR* (#3499) oder ein Hash ohne Teil (#3505).
            material_remap_[kCarSkinMaterial] =
                paint_ ? paint_->attribute_or(car_attr::Material, string_hash("DEFAULT")) : string_hash("DEFAULT");
        }
        // Scheibentönung (Slot 115) ist kein Serienteil: ohne bleibt WINDSHIELD (0x56a130, Vorgabe 0x471a1dca), sonst
        // gilt das Material des Teils (Render 0x56dc30).
        material_remap_[kWindshieldMaterial] =
            tint_ ? tint_->attribute_or(car_attr::Material, kWindshieldMaterial) : kWindshieldMaterial;
    }

    uint32_t mapped_texture(uint32_t hash) const {
        auto it = texture_remap_.find(hash);
        return it != texture_remap_.end() ? it->second : hash;
    }

    bool texture_known(uint32_t hash) const {
        if (catalog_.has_texture(hash)) return true;
        if (!skin_name_.empty() && hash == string_hash(skin_name_)) return true;  // wird erzeugt
        if (wheel_skin_.hash && hash == wheel_skin_.hash) return true;
        for (const auto& s : sources_)
            if (s.second.alpha.count(hash)) return true;
        return false;
    }

    TextureAlpha texture_alpha(uint32_t hash) const {
        if (wheel_skin_.hash && hash == wheel_skin_.hash) return wheel_alpha_;
        for (const auto& s : sources_) {
            auto it = s.second.alpha.find(hash);
            if (it != s.second.alpha.end()) return it->second;
        }
        return catalog_.texture_alpha(hash);
    }

    const CarPart* slot_part(CarSlot slot) const { return slots_[static_cast<int>(slot)]; }
    bool wide() const { return slot_part(CarSlot::WideBody) != nullptr; }
    const char* door_line() const {
        return door_line_suffix(slot_part(CarSlot::WideBody), slot_part(CarSlot::FrontBumper),
                                slot_part(CarSlot::RearBumper), slot_part(CarSlot::Body));
    }

    // RideInfo::UpdatePartsEnabled 0x57ea80: mit Breitbau fallen Stoßstangen, Karosserie, Schweller und die
    // Aufkleberflächen 22..25 weg, es gelten die Breitbauflächen 26..29; ohne Breitbau gelten nur 22..25.
    // Das Ausblenden einzelner Slots per Attribut trifft bei den Daten nur den Haubenaufkleber (siehe oben).
    bool slot_enabled(int slot) const {
        if (slot >= kFirstWideDecalSlot && slot < kGeometrySlotCount) return wide();
        if (!wide()) return true;
        return slot != static_cast<int>(CarSlot::FrontBumper) && slot != static_cast<int>(CarSlot::RearBumper) &&
               slot != static_cast<int>(CarSlot::Body) && slot != static_cast<int>(CarSlot::Skirt) &&
               !(slot >= kFirstDoorDecalSlot && slot < kFirstWideDecalSlot);
    }

    SurfaceLook look_for(const Solid& solid, const MeshGroup& g, CarSlot slot) {
        SurfaceLook look;
        const uint32_t raw_tex =
            g.texture_slot < solid.texture_hashes.size() ? solid.texture_hashes[g.texture_slot] : 0;
        const std::optional<WindowPane> pane = window_pane(raw_tex);
        look.texture = pane ? pane->texture(0) : mapped_texture(raw_tex);
        // Aufkleberflächen: je Zone eigene Belegung der Platzhalter DUMMY_DECAL1..8 (0x56c3d0). Leere Plätze bleiben
        // beim Platzhalter, der in keiner Datei steht: dort zeichnet auch das Spiel nichts.
        const int zone = car_decal_zone(static_cast<int>(slot));
        if (zone >= 0)
            for (int k = 0; k < kDecalsPerZone; ++k)
                if (decals_[zone][k] && raw_tex == string_hash("DUMMY_DECAL" + std::to_string(k + 1)))
                    look.texture = decals_[zone][k];
        if (look.texture && !texture_known(look.texture) &&
            std::find(out_.missing_textures.begin(), out_.missing_textures.end(), look.texture) ==
                out_.missing_textures.end())
            out_.missing_textures.push_back(look.texture);
        const TextureAlpha alpha = texture_alpha(look.texture);
        look.translucent = alpha.blend != 0;
        look.alpha_test = alpha.usage == 1;
        look.mesh_flags = solid.mesh_flags;

        uint32_t mat_hash = 0;
        if (g.material_slot != 0xff && g.material_slot < solid.material_hashes.size())
            mat_hash = solid.material_hashes[g.material_slot];
        mat_hash = part_material(mat_hash, slot);
        look.material = car_material_constants(catalog_.material(mat_hash));
        return look;
    }

    // Liefert das Solid eines Teils in der gewünschten Detailstufe; fehlt es, LOD B wie 0x56a130.
    const Solid* solid_of(const CarPart& part, int lod) {
        const PartSource* src = source_for(part);
        if (!src) {
            out_.problems.push_back(part.name + ": Teileordner fehlt");
            return nullptr;
        }
        const uint32_t want = part.solid_for_lod(lod);
        if (const Solid* s = want ? src->find(want) : nullptr) return s;
        if (const Solid* s = part.lod_solids[1] ? src->find(part.lod_solids[1]) : nullptr) return s;
        const std::string what = part.name + " (Slot " + std::to_string(part.slot) + ")";
        if (std::find(out_.absent_parts.begin(), out_.absent_parts.end(), what) == out_.absent_parts.end())
            out_.absent_parts.push_back(what);
        return nullptr;
    }

    size_t add_solid(const Solid& s) {
        auto it = solid_index_.find(s.hash);
        if (it != solid_index_.end()) return it->second;
        out_.solids.push_back(s);
        return solid_index_[s.hash] = out_.solids.size() - 1;
    }

    void add_piece(const Solid& s, CarSlot slot, const Mat4& local, int wheel = -1) {
        if (!CarMesh::supports(s)) {
            out_.problems.push_back(s.name + ": Vertexformat nicht 36 Byte");
            return;
        }
        CarPiece p;
        p.solid = add_solid(s);
        p.slot = slot;
        p.local = local;
        p.wheel = wheel;
        for (const MeshGroup& g : s.groups) p.looks.push_back(look_for(s, g, slot));
        add_panes(s, p);
        out_.pieces.push_back(std::move(p));
    }

    void add_panes(const Solid& s, CarPiece& p) const {
        for (size_t i = 0; i < s.groups.size(); ++i) {
            const size_t slot = s.groups[i].texture_slot;
            const auto pane = slot < s.texture_hashes.size() ? window_pane(s.texture_hashes[slot]) : std::nullopt;
            if (!pane) continue;
            PaneLooks looks{i, pane->window, {}};
            for (size_t stage = 0; stage < looks.stages.size(); ++stage) {
                const uint32_t texture = pane->texture(static_cast<int>(stage));
                const TextureAlpha alpha = texture_alpha(texture);
                looks.stages[stage] = {texture, alpha.blend != 0, alpha.usage == 1};
            }
            p.panes.push_back(looks);
        }
    }

    // 0x58d800: the first marker of each name in the body solids.
    void find_breakable_parts() {
        BreakablePlaces& places = out_.breakable;
        places.bounds_min = out_.bounds_min;
        places.bounds_max = out_.bounds_max;
        const PartSource& source = sources_.at(info_.hash());
        for (const uint32_t solid : marker_solids_) {
            const auto it = source.markers.find(solid);
            if (it == source.markers.end()) continue;
            for (const SolidMarker& m : it->second) {
                const std::optional<BreakablePart> part = breakable_part(m.hash);
                if (!part) continue;
                std::optional<Vec3>& place = places.parts.at(static_cast<size_t>(*part));
                if (!place) place = m.position();
            }
        }
    }

    static bool placed_elsewhere(int slot) {
        // Render 0x56dc30 zeichnet 0xf..0x12 nicht im Slot-Durchlauf: Auspuff und Kennzeichen an Markern,
        // Bremse und Rad je Rad mit eigener Matrix.
        return slot >= static_cast<int>(CarSlot::Exhaust) && slot <= static_cast<int>(CarSlot::LicensePlate);
    }

    void place_body_parts() {
        for (int s = 0; s < kGeometrySlotCount; ++s) {
            if (!slots_[s] || placed_elsewhere(s) || !slot_enabled(s)) continue;
            // Spiegel (3, 4) zeichnet Render nur bis LOD B.
            const bool mirror =
                s == static_cast<int>(CarSlot::LeftMirror) || s == static_cast<int>(CarSlot::RightMirror);
            if (mirror && options_.lod >= 2) continue;
            if (const Solid* solid = solid_of(*slots_[s], options_.lod)) {
                add_piece(*solid, static_cast<CarSlot>(s), Mat4::identity());
                // Markerquelle wie 0x56a130: LOD-A-Solid des Slots (sonst B).
                if (const Solid* a = solid_of(*slots_[s], 0)) marker_solids_.push_back(a->hash);
            }
        }
    }

    void place_wheels() {
        const CarPart* part = slots_[static_cast<int>(CarSlot::Wheel)];
        if (!part) {
            out_.problems.push_back("kein Rad-Teil (Slot 17)");
            return;
        }
        const Solid* solid = solid_of(*part, options_.lod);
        if (!solid) return;
        for (size_t i = 0; i < info_.wheels.size(); ++i) {
            const CarWheel& w = info_.wheels[i];
            // 0x56f945: Breite 0 -> Modellbreite 0.184, Skalierung y = Breite / 0.184, Verschiebung -Breite * 0.5.
            const float width = w.width != 0 ? w.width : kWheelModelWidth;
            const float track = wide() ? w.wide_track : w.track;
            const float side = track >= 0 ? 1.0f : -1.0f;
            Mat4 local = scaling(1, width * (1.0f / kWheelModelWidth), 1) * translation({0, -width * kWheelHalf, 0});
            // Das Rad-Solid hat die Felgenseite bei y = 0 und die Rückwand (PLAINNOTHING/TIREBACK) bei y = max:
            // so steht es rechts richtig, links wird es um z gedreht (Daten RX7_KIT00_WHEEL_A, TAXI_TIRE_FRONT_A).
            // Im Spiel steckt diese Drehung vermutlich in der Matrix, die Render vor die Radmatrix setzt (nicht
            // gelesen).
            if (side > 0) local = local * turn_around_z();
            CarWheelMount& mount = out_.wheel_mounts[i];
            mount.hub = {w.hub.x, 0, w.hub.z};
            mount.lateral = track - side * width * kWheelHalf;
            add_piece(*solid, CarSlot::Wheel, local, static_cast<int>(i));
        }
        place_brakes(*part);
    }

    void place_brakes(const CarPart& wheel) {
        const CarPart* part = slot_part(CarSlot::Brake);
        if (!part || options_.lod >= kBrakeLodEnd) return;
        const Solid* solid = solid_of(*part, options_.lod);
        if (!solid) return;
        const std::vector<SolidMarker> markers = wheel_markers(wheel);
        for (size_t i = 0; i < info_.wheels.size(); ++i) {
            const CarWheel& w = info_.wheels[i];
            const BrakeMount mount =
                brake_mount(wide() ? w.wide_track : w.track, w.width != 0 ? w.width : kWheelModelWidth, markers);
            out_.wheel_mounts[i].brake_lateral = mount.lateral;
            add_piece(*solid, CarSlot::Brake, mount.local, static_cast<int>(i));
        }
    }

    // Markers of the LOD A wheel solid.
    std::vector<SolidMarker> wheel_markers(const CarPart& wheel) {
        const Solid* a = solid_of(wheel, 0);
        const PartSource* src = source_for(wheel);
        if (!a || !src) return {};
        const auto it = src->markers.find(a->hash);
        return it != src->markers.end() ? it->second : std::vector<SolidMarker>();
    }

    void place_at_markers(CarSlot slot, const uint32_t* hashes, size_t count) {
        const CarPart* part = slots_[static_cast<int>(slot)];
        if (!part) return;
        const Solid* solid = solid_of(*part, options_.lod);
        if (!solid) return;
        const PartSource& car_src = sources_.at(info_.hash());
        size_t placed = 0;
        for (uint32_t solid_hash : marker_solids_) {
            auto it = car_src.markers.find(solid_hash);
            if (it == car_src.markers.end()) continue;
            for (const SolidMarker& m : it->second) {
                if (std::find(hashes, hashes + count, m.hash) == hashes + count) continue;
                add_piece(*solid, slot, marker_basis() * m.matrix);
                ++placed;
            }
        }
        if (placed == 0) out_.problems.push_back(part->name + ": kein passender Marker am Auto");
    }

    // 0x56a130: Hüllquader über die Teile der Slots 0..0x1d, um 0.1 erweitert. Hier aus den Vertices der
    // Karosserieteile (Räder an ihrer Ruhestelle); das Spiel nimmt die Quader aus den Solid-Köpfen (vermutet
    // gleichwertig).
    void compute_bounds() {
        Vec3 lo = {1e9f, 1e9f, 1e9f}, hi = {-1e9f, -1e9f, -1e9f};
        std::vector<Vec3> points;
        for (const CarPiece& p : out_.pieces) {
            if (p.slot == CarSlot::Brake) continue;  // inside the wheels
            const Solid& s = out_.solids[p.solid];
            Mat4 m = p.local;
            if (p.wheel >= 0) {
                const CarWheelMount& w = out_.wheel_mounts[p.wheel];
                m = m * translation({w.hub.x, w.lateral, w.hub.z});
            }
            for (uint32_t v = 0; v < s.vertex_count; ++v) {
                Vec3 pos;
                std::memcpy(&pos, s.vertices.data() + size_t(v) * s.vertex_stride, sizeof(pos));
                pos = transform_point(pos, m);
                points.push_back({pos.x, pos.y, 0.0f});
                lo = {std::min(lo.x, pos.x), std::min(lo.y, pos.y), std::min(lo.z, pos.z)};
                hi = {std::max(hi.x, pos.x), std::max(hi.y, pos.y), std::max(hi.z, pos.z)};
            }
        }
        if (lo.x > hi.x) lo = hi = {};
        out_.bounds_min = lo - Vec3{kBoundsMargin, kBoundsMargin, kBoundsMargin};
        out_.bounds_max = hi + Vec3{kBoundsMargin, kBoundsMargin, kBoundsMargin};
        out_.shadow_outline = convex_hull_xy(std::move(points));
    }

    const TextureImage* own_texture(const std::string& name) const {
        const uint32_t h = string_hash(name);
        for (const auto& s : sources_)
            if (const TextureImage* t = find_texture(s.second.textures, h)) return t;
        return nullptr;
    }

    void collect_textures() {
        TextureImage skin;
        if (paint_) {
            CarSkinSources s;
            s.name = skin_name_;
            s.vinyl_file = path_join(cars_dir(info_.name), "VINYLS.BIN");
            s.paint = paint_;
            s.vinyls = &vinyls_;
            std::copy_n(colours_.begin(), s.block_colours.size(), s.block_colours.begin());
            const std::string line = info_.name + door_line();
            s.door_line = own_texture(line);
            s.door_line_mask = own_texture(line + "_MASK");
            s.block_pattern = catalog_.shared_texture(string_hash("DUMMY_SKIN1"));
            skin = build_car_skin(s, out_.problems);
        }
        for (auto& s : sources_)
            for (TextureImage& t : s.second.textures) out_.textures.push_back(std::move(t));
        if (paint_) out_.textures.push_back(std::move(skin));
        if (wheel_skin_.hash) out_.textures.push_back(std::move(wheel_skin_));
    }

    const CarCatalog& catalog_;
    const CarTypeInfo& info_;
    CarOptions options_;
    CarAssembly out_;
    std::unordered_map<uint32_t, PartSource> sources_;  // Autohash -> Ordner
    std::array<const CarPart*, kGeometrySlotCount> slots_{};
    const CarPart* paint_ = nullptr;
    const CarPart* tint_ = nullptr;
    const CarPart* neon_ = nullptr;
    // Farbteile der Slots 37..41: Motor, Spoiler, Bremse, Endrohr, Felgen.
    static constexpr int kPartColours = 5, kSpoilerColour = 1, kBrakeColour = 2, kExhaustColour = 3, kRimColour = 4;
    std::array<const CarPart*, kPartColours> colours_{};
    TextureImage wheel_skin_;
    TextureAlpha wheel_alpha_;
    std::vector<CarVinylLayer> vinyls_;
    CarDecalTextures decals_{};
    std::string skin_name_;  // erzeugte Lackhaut "<AUTO>_SKIN1_<LACK>", leer bei Verkehrsautos und ohne Lackteil
    std::unordered_map<uint32_t, uint32_t> texture_remap_;
    std::unordered_map<uint32_t, uint32_t> material_remap_;
    std::unordered_map<uint32_t, size_t> solid_index_;
    std::vector<uint32_t> marker_solids_;
};

using ShadowVertex = car_model_detail::ShadowVertex;

// The ground under one point of the shadow, as a plane.
struct ShadowGround {
    Vec3 point;
    GroundHit hit;
    bool found = false;

    float height_at(const Vec3& p) const {
        const Vec3& n = hit.normal;
        return hit.height - (n.x * (p.x - point.x) + n.y * (p.y - point.y)) / n.z;
    }
};

// 0..1, how far the car is off the ground. Render 0x56e35e..0x56e431 asks for the ground below the origin of the car;
// here the planes under the inner four points of the shadow answer, which saves that query. The original measures from
// the origin itself, here a car on its wheels counts as 0.
float shadow_lift(const ShadowGround (&ground)[16], const Vec3& origin, float ground_offset) {
    float sum = 0;
    int found = 0;
    for (int k : {5, 6, 9, 10}) {
        if (!ground[k].found) continue;
        sum += ground[k].height_at(origin);
        ++found;
    }
    if (found == 0) return 0;
    const float clearance = origin.z - sum / static_cast<float>(found) - ground_offset;
    return clearance < kShadowRestSlack ? 0.0f : std::min(clearance / kShadowFadeHeight, 1.0f);
}

}  // namespace

uint32_t car_neon_argb(const CarNeon& neon, float time, float fade) {
    // 0x56f061..0x56f17a: Farben zwischen den beiden Werten mit |sin 4,7 t| (Konstanten 0x6b5d94, 0x6b5d90,
    // 0x6b5d8c, 0x6b5d98), Alpha dazu ein Flackern aus zwei weiteren Sinuskurven, mal dem Schattenfaktor.
    const float s = std::fabs(std::sin(4.7f * time));
    int v[4];
    for (int i = 0; i < 4; ++i) v[i] = neon.colour[i] + int(float(neon.colour2[i] - neon.colour[i]) * s);
    v[3] += int(1.2f * std::fabs(std::sin(7.2f * time)) * std::fabs(std::sin(6.1f * time)));
    v[3] = int(float(v[3]) * fade);
    for (int& c : v) c = std::min(254, std::max(0, c));
    return uint32_t(v[3]) << 24 | uint32_t(v[0]) << 16 | uint32_t(v[1]) << 8 | uint32_t(v[2]);
}

CarMaterialConstants car_material_constants(const CarMaterial* m) {
    CarMaterialConstants c;
    if (!m) return c;
    copy4(c.diffuse_min, m->diffuse_min, m->alpha);
    copy4(c.diffuse_range, m->diffuse_range, m->alpha_range);
    copy4(c.specular_min, m->specular_min, 0);
    copy4(c.specular_range, m->specular_range, 0);
    copy4(c.envmap_min, m->envmap_min, 0);
    copy4(c.envmap_range, m->envmap_range, 0);
    c.specular_power = kSpecularPowerScale * m->specular_power;
    c.envmap_power = m->envmap_power;
    return c;
}

CarCatalog::CarCatalog(const std::string& data_dir) : data_dir_(data_dir) {
    const ChunkFile globalb = ChunkFile::load(path_join(path_join(data_dir, "Global"), "GLOBALB.BUN"));
    parts_ = CarPartDatabase::load(globalb);
    cars_ = load_car_types(globalb);
    materials_ = load_materials(globalb);
    for (size_t i = 0; i < materials_.size(); ++i) material_index_.emplace(materials_[i].hash, i);
    textures_ = load_texture_packs(globalb);
    alpha_ = load_texture_alpha(globalb);
    const std::string shared = path_join(path_join(data_dir, "Cars"), "TEXTURES.BIN");
    if (file_exists(shared)) {
        const ChunkFile pack = ChunkFile::load(shared);
        for (TextureImage& t : load_texture_packs(pack)) textures_.push_back(std::move(t));
        for (const auto& kv : load_texture_alpha(pack)) alpha_.insert(kv);
    }
}

const CarTypeInfo& CarCatalog::car(const std::string& name) const {
    for (const CarTypeInfo& c : cars_)
        if (c.name == name) return c;
    throw std::runtime_error("Auto '" + name + "' steht nicht in CarTypeInfo (GLOBALB 0x34600)");
}

const CarMaterial* CarCatalog::material(uint32_t hash) const {
    auto it = material_index_.find(hash);
    return it != material_index_.end() ? &materials_[it->second] : nullptr;
}

void CarCatalog::upload_textures(TextureCache& textures) const {
    textures.add_all(textures_);
}

TextureAlpha CarCatalog::texture_alpha(uint32_t hash) const {
    auto it = alpha_.find(hash);
    return it != alpha_.end() ? it->second : TextureAlpha();
}

CarAssembly assemble_car(const CarCatalog& catalog, const std::string& car, const CarOptions& options) {
    return Builder(catalog, car, options).build();
}

Vec3 CarScene::eye() const {
    // v_Ansicht = v * R + t, also Auge = -t * R^T (R orthogonal, auch mit Determinante -1).
    const float t[3] = {view.m[3][0], view.m[3][1], view.m[3][2]};
    Vec3 e;
    e.x = -(t[0] * view.m[0][0] + t[1] * view.m[0][1] + t[2] * view.m[0][2]);
    e.y = -(t[0] * view.m[1][0] + t[1] * view.m[1][1] + t[2] * view.m[1][2]);
    e.z = -(t[0] * view.m[2][0] + t[1] * view.m[2][1] + t[2] * view.m[2][2]);
    return e;
}

Vec3 CarScene::forward() const {
    return normalize(Vec3{view.m[0][2], view.m[1][2], view.m[2][2]});
}

Mat4 car_wheel_matrix(const CarPiece& piece, const CarWheelMount& mount, const CarWheelPose& pose) {
    // The original passes the brake pass its own wheel matrices without the spin.
    const bool brake = piece.slot == CarSlot::Brake;
    // Radmatrix (im Spiel aus dem Fahrzeug, FUN_0042a120): Drehung um die Radachse y, dann Lenkung um z, Nabe mit
    // Einfederung. Render nullt deren y-Verschiebung und schiebt danach um den Querversatz.
    const float angle = brake ? 0.0f : pose.spin;
    const float cs = std::cos(angle), ss = std::sin(angle);
    Mat4 spin = Mat4::identity();
    spin.m[0][0] = cs;
    spin.m[0][2] = -ss;
    spin.m[2][0] = ss;
    spin.m[2][2] = cs;
    const float ct = std::cos(pose.steer), st = std::sin(pose.steer);
    Mat4 steer = Mat4::identity();
    steer.m[0][0] = ct;
    steer.m[0][1] = st;
    steer.m[1][0] = -st;
    steer.m[1][1] = ct;
    const Mat4 wheel = spin * steer * translation({mount.hub.x, 0, mount.hub.z + pose.compression});
    return piece.local * wheel * translation({0, brake ? mount.brake_lateral : mount.lateral, 0});
}

CarModel::CarModel(GfxDevice* device, TextureCache& textures, const CarAssembly& assembly)
    : car_(assembly.car),
      ground_offset_(assembly.ground_offset),
      bounds_min_(assembly.bounds_min),
      bounds_max_(assembly.bounds_max),
      shadow_outline_(assembly.shadow_outline),
      shadow_texture_(assembly.shadow_texture),
      shadow_texture_front_end_(assembly.shadow_texture_front_end),
      neon_(assembly.neon),
      wheel_mounts_(assembly.wheel_mounts) {
    textures.add_all(assembly.textures);
    for (const Solid& s : assembly.solids) meshes_.push_back(std::make_unique<CarMesh>(device, s));
    for (const CarPiece& p : assembly.pieces) pieces_.push_back({meshes_.at(p.solid).get(), p});
    for (const std::string& p : assembly.problems) log_line("Auto %s: %s", car_.c_str(), p.c_str());
}

CarModel::~CarModel() = default;

Mat4 CarModel::piece_world(const CarPiece& piece, const CarPose& pose) const {
    const Mat4 local =
        piece.wheel >= 0 ? car_wheel_matrix(piece, wheel_mounts_[piece.wheel], pose.wheels[piece.wheel]) : piece.local;
    return local * pose.body;
}

void CarModel::draw_shape(GfxDevice* device, const CarPose& pose,
                          const std::function<void(const Mat4& world)>& place) const {
    for (const Piece& piece : pieces_) {
        if (piece.lost) continue;
        place(piece_world(piece.info, pose));
        piece.mesh->draw_shape(device, piece.info.looks);
    }
}

void CarModel::draw(GfxDevice* device, const TextureCache& textures, const CarScene& scene, const CarPose& pose) const {
    if (scene.shadow) draw_shadow(device, textures, scene, pose);

    // Lichtaufbau einmal je Auto in der Welt (PathB 0x542e40), dann je Teil in dessen Raum (0x542400, 0x542c20).
    const Vec3 position{pose.body.m[3][0], pose.body.m[3][1], pose.body.m[3][2]};
    const HarmonicCoeffs world_light = car_harmonics_world(scene.forward(), scene.lighting, position,
                                                           scene.lamps ? scene.lamps->query(position) : LightHits{});
    const Vec3 eye = scene.eye();
    params_.resize(pieces_.size());
    for (size_t i = 0; i < pieces_.size(); ++i) {
        CarDrawParams& p = params_[i];
        p.world = piece_world(pieces_[i].info, pose);
        p.view = scene.view;
        p.projection = scene.projection;
        const Mat4 frame = rigid(p.world);
        p.rig.harmonic = sh_to_local(world_light, frame);
        p.rig.local_eye = local_eye_position(frame, eye);
        p.reflections = scene.environment != nullptr;
    }
    const render::StateSnapshot saved = device->save_state();
    begin_car_pass(device, scene.environment ? scene.environment->texture() : nullptr);
    // Undurchsichtig vor durchsichtig (eigene Reihenfolge; die Warteschlange des Spiels sortiert nach Effekt und
    // Textur).
    for (bool translucent : {false, true})
        for (size_t i = 0; i < pieces_.size(); ++i)
            if (!pieces_[i].lost)
                pieces_[i].mesh->draw(device, textures, params_[i], pieces_[i].info.looks, translucent);
    end_car_pass(device);
    device->restore_state(saved);
}

void CarModel::draw_shadow(GfxDevice* device, const TextureCache& textures, const CarScene& scene,
                           const CarPose& pose) const {
    const bool front_end = scene.lighting == CarLightingScene::FrontEnd;
    // Ohne Schattentextur kein Schatten: 0x56ac62 sucht sie ohne Ersatz, Render springt bei 0 vorbei (0x56f22f).
    const uint32_t hash = front_end ? shadow_texture_front_end_ : shadow_texture_;
    const bool shadow = textures.drawable(hash);
    const bool neon = neon_.texture != 0 && textures.drawable(neon_.texture);
    const bool high_quality = scene.shadow >= 2 && textures.drawable(kShadowRampHash);
    if (!shadow && !neon && !high_quality) return;
    // Point k of the 4x4 grid on the plane of the wheels, the box of the car scaled by grow.
    const float scale_x = front_end ? kShadowScaleXFrontEnd : kShadowScaleXInGame;
    const float scale_y = front_end ? kShadowScaleYFrontEnd : kShadowScaleYInGame;
    auto grid_point = [&](int k, float grow) {
        const float sx = scale_x * grow, sy = scale_y * grow;
        const float x0 = bounds_min_.x * sx, x1 = bounds_max_.x * sx;
        const float y0 = bounds_min_.y * sy, y1 = bounds_max_.y * sy;
        const int i = k % 4, j = k / 4;
        return transform_point({x0 + (x1 - x0) * i / 3.0f, y0 + (y1 - y0) * j / 3.0f, -ground_offset_}, pose.body);
    };
    // GroundQuery__FindSurfaceBelow 0x440a40 per grid point, so the shadow follows slopes and does not sink under the
    // road when the body rolls or bounces.
    ShadowGround ground[16];
    if (!front_end && scene.ground)
        for (int k = 0; k < 16; ++k) {
            ground[k].point = grid_point(k, 1.0f);
            ground[k].found = scene.ground->query(ground[k].point, ground[k].hit);
        }
    const Vec3 origin = {pose.body.m[3][0], pose.body.m[3][1], pose.body.m[3][2]};
    const float lift = shadow_lift(ground, origin, ground_offset_);
    const float grow = kShadowHeightGrowth * lift + 1.0f;
    // The neon fades with the shadow (0x56f003, 0x56f176).
    const float strength = std::clamp(pose.body.m[2][2], 0.0f, 1.0f) * (1.0f - lift);
    const int alpha =
        std::clamp(static_cast<int>(strength * (front_end ? kShadowAlphaFrontEnd : kShadowAlphaInGame)), 0, 254);
    const uint32_t color = (uint32_t(alpha) << 24) | 0x808080u;

    ShadowVertex v[16];
    for (int k = 0; k < 16; ++k) {
        Vec3 p = grid_point(k, grow);
        if (front_end)
            p.z = kShadowFloorFrontEnd;
        else
            p.z = (ground[k].found ? ground[k].height_at(p) : p.z) + kShadowLiftInGame;
        if ((((k >> 1) ^ k) & 5) == 5) p.z += kShadowInnerLift;
        const int column = k % 4, row = k / 4;
        v[k] = {p.x, p.y, p.z, color, float(column) / 3.0f, float(row) / 3.0f};
    }
    if (front_end)  // Frontend: feste Höhe in der Welt, das Auto steht dort auf z = 0 (vermutet)
        for (ShadowVertex& sv : v) sv.z += pose.body.m[3][2] - ground_offset_;
    uint16_t idx[54];
    int n = 0;
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            const uint16_t a = uint16_t(j * 4 + i), b = uint16_t(a + 1), c = uint16_t(a + 4), d = uint16_t(a + 5);
            for (uint16_t q : {a, b, d, a, d, c}) idx[n++] = q;
        }

    // Car Shadow level 2: the original high-quality path (0x56dc30, condition 1 < [0x700e7c]) adds a projected
    // silhouette shadow with SHADOWRAMP around the regular blob. Here that is the convex footprint of the car: a
    // filled polygon with a soft ramp border [0x6b5e08] = 0.333 m wide (u = 0 opaque, u = 1 nearly clear).
    std::vector<ShadowVertex> ramp;
    std::vector<uint16_t> ramp_idx;
    if (high_quality && shadow_outline_.size() >= 3) {
        const size_t hn = shadow_outline_.size();
        const uint32_t ramp_color = (uint32_t(alpha / 3) << 24) | 0x808080u;
        const auto ramp_point = [&](float lx, float ly) {
            Vec3 p = transform_point({lx, ly, -ground_offset_}, pose.body);
            if (front_end) {
                p.z = kShadowFloorFrontEnd;
            } else if (scene.ground) {
                GroundHit hit;
                p.z = scene.ground->query(p, hit) ? hit.height + kShadowLiftInGame : p.z + kShadowLiftInGame;
            } else {
                p.z += kShadowLiftInGame;
            }
            if (front_end) p.z += pose.body.m[3][2] - ground_offset_;
            return p;
        };
        Vec3 centre = {};
        for (const Vec3& p : shadow_outline_) {
            centre.x += p.x;
            centre.y += p.y;
        }
        centre.x /= float(hn);
        centre.y /= float(hn);
        const float w = kShadowRampWidth * grow;
        const auto edge_normal = [](const Vec3& a, const Vec3& b) {
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float len = std::sqrt(dx * dx + dy * dy);
            return len > 0 ? Vec3{dy / len, -dx / len, 0} : Vec3{};
        };
        std::vector<Vec3> hull(hn), outer(hn);
        for (size_t i = 0; i < hn; ++i) {
            const Vec3& p = shadow_outline_[i];
            const Vec3 n1 = edge_normal(shadow_outline_[(i + hn - 1) % hn], p);
            const Vec3 n2 = edge_normal(p, shadow_outline_[(i + 1) % hn]);
            const Vec3 off = normalize(n1 + n2) * w;
            hull[i] = ramp_point(p.x, p.y);
            outer[i] = ramp_point(p.x + off.x, p.y + off.y);
        }
        ramp.reserve(3 * hn + 1);
        const Vec3 cp = ramp_point(centre.x, centre.y);
        ramp.push_back({cp.x, cp.y, cp.z, ramp_color, 0.0f, 0.5f});
        for (const Vec3& p : hull) ramp.push_back({p.x, p.y, p.z, ramp_color, 0.0f, 0.0f});
        const uint16_t hull_base = uint16_t(ramp.size());
        for (const Vec3& p : hull) ramp.push_back({p.x, p.y, p.z, ramp_color, 0.0f, 0.0f});
        const uint16_t outer_base = uint16_t(ramp.size());
        for (const Vec3& p : outer) ramp.push_back({p.x, p.y, p.z, ramp_color, 1.0f, 0.0f});
        for (size_t i = 0; i < hn; ++i) {
            const uint16_t a = uint16_t(1 + i), b = uint16_t(1 + (i + 1) % hn);
            for (const uint16_t q : {uint16_t(0), a, b}) ramp_idx.push_back(q);
        }
        for (size_t i = 0; i < hn; ++i) {
            const size_t j = (i + 1) % hn;
            const uint16_t in0 = uint16_t(hull_base + i), in1 = uint16_t(hull_base + j);
            const uint16_t out0 = uint16_t(outer_base + i), out1 = uint16_t(outer_base + j);
            for (const uint16_t q : {in0, in1, out0, in1, out1, out0}) ramp_idx.push_back(q);
        }
    }

    draw_shadow_batch(device, textures, scene, v, idx, shadow, neon, strength, hash, ramp.data(), uint32_t(ramp.size()),
                      ramp_idx.data(), uint32_t(ramp_idx.size()), kShadowRampHash);
}

}  // namespace nfsu
