#include "scene/car_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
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
#if NFSU_D3D9
#include "gfx/shader.h"
#else
#include "gfx/native_render.h"
#include "platform/os.h"
#endif
#include "gfx/texture_cache.h"
#include "physics/ground.h"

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
constexpr float kWheelModelWidth = 0.184f;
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
constexpr float kShadowFloorFrontEnd = 0.02f, kShadowLiftInGame = 0.04f, kShadowInnerLift = 0.08f;
constexpr int kShadowAlphaFrontEnd = 0x5c, kShadowAlphaInGame = 0x72;
// Hüllquader 0x56a130: Kanten um [0x6cc7b8] = 0.1 nach außen.
constexpr float kBoundsMargin = 0.1f;

// Aufkleberslots: 19 Haube, ab 22 Türen und Seitenteile, ab 26 deren Breitbaufassungen (Namen Speed.exe 0x6f0970).
constexpr int kFirstDecalSlot = 19, kFirstDoorDecalSlot = 22, kFirstWideDecalSlot = 26;

// Pseudo-Autos der geteilten Teile (Autohash der Records = bStringHash des Ordnernamens unter Cars/).
const char* const kSharedPartDirs[] = {"WHEELS", "PLATES", "BRAKES", "EXHAUST"};

// Fensterflächen: Schlüssel im Solid -> Textur bei Schadensstufe 0. CarRenderInfo 0x56a130 legt die Schlüssel an,
// FUN_0056ca60 setzt die Werte aus den Tabellen 0x6f1b48 (WINDOW, WINDOW_DAMAGE0..2) und 0x6f1b58 (WINDOW2, ...).
const char* const kWindowKeys[] = {"WINDOW_FRONT",     "WINDOW_REAR",        "WINDOW_LEFT_FRONT",
                                   "WINDOW_LEFT_REAR", "WINDOW_RIGHT_FRONT", "WINDOW_RIGHT_REAR"};
// Zweite Fenstergruppe (Einträge 0x1ff..0x213 in 0x56a130); Namen nicht aufgelöst, nur die Hashes sind belegt.
constexpr uint32_t kWindow2Keys[] = {0x90e09671, 0x13ee21f2, 0xd689a31b, 0xb8f3415c, 0x2433df4e, 0xf95d432f};

// Marker, an denen 0x56a130 Teile anhängt.
constexpr uint32_t kExhaustMarkers[] = {marker_hash::Exhaust,      marker_hash::LeftExhaust,
                                        marker_hash::RightExhaust, marker_hash::CentreExhaust,
                                        marker_hash::ExhaustLeft,  marker_hash::ExhaustRight};
constexpr uint32_t kPlateMarkers[] = {marker_hash::RearLicensePlate, marker_hash::LicensePlateRear};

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
        // Bremsscheiben (Slot 16) gibt es erst mit Bremsen-Tuning (garage.md: InstallPhysicsUpgrade 0x5047d0).
        slots_[static_cast<int>(CarSlot::Brake)] = nullptr;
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
            if (!paint && !tint && !neon &&
                (slot >= kGeometrySlotCount || slot == static_cast<uint8_t>(CarSlot::Brake)))
                continue;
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
            skin_name_ = car + "_SKIN1_" + paint_->name + (wide() ? "_WIDE" : "");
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
        for (const char* key : kWindowKeys) remap(string_hash(key), string_hash("WINDOW"));
        for (uint32_t key : kWindow2Keys) remap(key, string_hash("WINDOW2"));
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
        wheel_skin_ = composite_wheel_texture(name, *image, *mask, part_argb(*rim));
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

    bool wide() const { return slots_[static_cast<int>(CarSlot::WideBody)] != nullptr; }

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
        look.texture = mapped_texture(raw_tex);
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
        out_.pieces.push_back(std::move(p));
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
        for (const CarPiece& p : out_.pieces) {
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
                lo = {std::min(lo.x, pos.x), std::min(lo.y, pos.y), std::min(lo.z, pos.z)};
                hi = {std::max(hi.x, pos.x), std::max(hi.y, pos.y), std::max(hi.z, pos.z)};
            }
        }
        if (lo.x > hi.x) lo = hi = {};
        out_.bounds_min = lo - Vec3{kBoundsMargin, kBoundsMargin, kBoundsMargin};
        out_.bounds_max = hi + Vec3{kBoundsMargin, kBoundsMargin, kBoundsMargin};
    }

    // Farbe eines Lack- oder Vinylfarbteils (Slot 30).
    static uint32_t part_argb(const CarPart& p) {
        return car_paint_argb(p.attribute_or(car_attr::Red, 128), p.attribute_or(car_attr::Green, 128),
                              p.attribute_or(car_attr::Blue, 128), p.attribute_or(string_hash("GLOSS"), 0));
    }

    const TextureImage* own_texture(const std::string& name) const {
        const uint32_t h = string_hash(name);
        for (const auto& s : sources_)
            if (const TextureImage* t = find_texture(s.second.textures, h)) return t;
        return nullptr;
    }

    void collect_textures() {
        if (paint_) {
            // CompositeSkin 0x5a9ce0: Grundfarbe mit GLOSS als Alpha, Ebenen Haube/Spoiler (Presets: keine), Vinyls und
            // Türlinie (GetDoorLineHash 0x5a96b0: <AUTO>_DOORLINE, mit Breitbau _WIDEBODY) mit Maske "<Name>_MASK".
            const std::string doorline = info_.name + (wide() ? "_DOORLINE_WIDEBODY" : "_DOORLINE");
            // Vinyls liegen in Cars/<AUTO>/VINYLS.BIN; nur die gebrauchten werden entpackt.
            std::vector<TextureImage> vinyl_textures;
            const std::string vinyl_file = path_join(cars_dir(info_.name), "VINYLS.BIN");
            if (!vinyls_.empty() && file_exists(vinyl_file)) {
                std::vector<uint32_t> wanted;
                for (const CarVinylLayer& v : vinyls_) {
                    wanted.push_back(string_hash(v.texture));
                    wanted.push_back(string_hash(v.texture + "_MASK"));
                }
                vinyl_textures = load_texture_packs(ChunkFile::load(vinyl_file), &wanted);
                // VINYLS.BIN (alle Records P8) speichert die Palette als B G R A, anders als die übrigen Pakete: den
                // Tausch von load_texture_packs zurücknehmen. Gefolgert aus den Daten und aus der Gewichtung im Mischer
                // 0x5a8a50; sonst wirkt die erste Vinylfarbe nicht (einfarbige Vinyls sind rein rot gemalt) und die
                // Logos tauschen Rot und Blau.
                for (TextureImage& t : vinyl_textures)
                    if (t.format == PixelFormat::A8R8G8B8)
                        for (size_t i = 0; i + 3 < t.pixels.size(); i += 4) std::swap(t.pixels[i], t.pixels[i + 2]);
            }
            std::vector<SkinLayer> layers;
            for (const CarVinylLayer& v : vinyls_) {
                SkinLayer layer;
                layer.image = find_texture(vinyl_textures, string_hash(v.texture));
                layer.mask = find_texture(vinyl_textures, string_hash(v.texture + "_MASK"));
                if (!layer.image || !layer.mask) {
                    out_.problems.push_back(v.texture + ": Vinyl oder Maske fehlt");
                    continue;
                }
                layer.remap = v.remap;
                // Leere Farbplätze: reines Rot, Grün, Blau ohne Alpha (0x5aa1a7: 0xff << 8 * k vor dem Umsortieren).
                for (size_t c = 0; c < layer.colours.size(); ++c)
                    layer.colours[c] = v.colours[c] ? part_argb(*v.colours[c]) : 0x00ff0000u >> (8 * c);
                layers.push_back(layer);
            }
            SkinLayer line;
            line.image = own_texture(doorline);
            line.mask = own_texture(doorline + "_MASK");
            layers.push_back(line);
            // Größe der Haut: wie die Türlinie (GetTempCarSkinTextures 0x5aa2d0 nicht gelesen), sonst 512.
            const TextureImage* ref = line.image;
            const uint16_t w = ref ? ref->width : 512, h = ref ? ref->height : 512;
            const uint8_t mips = ref ? ref->mip_count : 1;
            size_t skipped = 0;
            skin_ = composite_car_skin(skin_name_, part_argb(*paint_), layers, w, h, mips, &skipped);
            skin_.hash = string_hash(skin_name_);
            if (skipped) out_.problems.push_back(skin_name_ + ": Ebene ohne passende Maske übersprungen");
            // Teilefarben in ihre Blöcke, ohne Wahl die Grundfarbe (CompositeSkin 0x5a9ce0).
            if (const TextureImage* pattern = catalog_.shared_texture(string_hash("DUMMY_SKIN1"))) {
                std::array<uint32_t, 4> blocks{};
                for (size_t c = 0; c < blocks.size(); ++c) blocks[c] = part_argb(colours_[c] ? *colours_[c] : *paint_);
                paint_skin_blocks(skin_, *pattern, blocks);
            }
        }
        for (auto& s : sources_)
            for (TextureImage& t : s.second.textures) out_.textures.push_back(std::move(t));
        if (paint_) out_.textures.push_back(std::move(skin_));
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
    static constexpr int kPartColours = 5, kSpoilerColour = 1, kExhaustColour = 3, kRimColour = 4;
    std::array<const CarPart*, kPartColours> colours_{};
    TextureImage wheel_skin_;
    TextureAlpha wheel_alpha_;
    std::vector<CarVinylLayer> vinyls_;
    CarDecalTextures decals_{};
    std::string skin_name_;  // erzeugte Lackhaut "<AUTO>_SKIN1_<LACK>", leer bei Verkehrsautos und ohne Lackteil
    TextureImage skin_;
    std::unordered_map<uint32_t, uint32_t> texture_remap_;
    std::unordered_map<uint32_t, uint32_t> material_remap_;
    std::unordered_map<uint32_t, size_t> solid_index_;
    std::vector<uint32_t> marker_solids_;
};

// Schatten: Vertex wie world.efx (FVF XYZ | DIFFUSE | TEX1).
struct ShadowVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};

#if !NFSU_D3D9
constexpr const char* kShadowVs = R"GLSL(
layout(std140) uniform ShadowTransform {
    mat4 clip;
} shadow;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec4 v_uv;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * shadow.clip);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0;
}
)GLSL";
constexpr const char* kShadowFs = R"GLSL(
uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    render_out(texture(s0, v_uv.xy) * v_rgba * 2.0);
}
)GLSL";

struct CarShadowNativeResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layout;
    std::unique_ptr<render::Pipeline> normal_pipeline;
    std::unique_ptr<render::Pipeline> additive_pipeline;

    CarShadowNativeResources(render::Device& dev, bool)
        : device(&dev),
          program(gfx::make_program(dev, kShadowVs, kShadowFs, {{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}},
                                    {{"ShadowTransform", 0}}, {{"s0", 0}})),
          params(gfx::make_uniform_buffer(dev, 64)),
          layout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                  {4, 0, 12, 4, render::AttributeType::UByteBGRA, true, 0},
                  {6, 0, 16, 2, render::AttributeType::Float, false, 0}},
                 {{0, 24}}) {
        for (int i = 0; i < 2; ++i) {
            render::PipelineDesc pd;
            pd.program = program.get();
            pd.layout = &layout;
            pd.depth.test = true;
            pd.depth.write = false;
            pd.depth.func = render::CompareFunc::LessEqual;
            pd.blend.enabled = true;
            pd.blend.src = render::BlendFactor::SrcAlpha;
            pd.blend.dst = i == 0 ? render::BlendFactor::InvSrcAlpha : render::BlendFactor::One;
            pd.cull = render::CullMode::None;
            auto pipe = dev.create_pipeline(pd);
            if (i == 0)
                normal_pipeline = std::move(pipe);
            else
                additive_pipeline = std::move(pipe);
        }
    }
};

std::unordered_map<uint64_t, CarShadowNativeResources*>& shadow_cache() {
    static std::unordered_map<uint64_t, CarShadowNativeResources*> cache;
    return cache;
}

CarShadowNativeResources& shadow_resources(render::Device* device) {
    auto& cache = shadow_cache();
    auto& slot = cache[device->serial()];
    if (!slot) slot = new CarShadowNativeResources(*device, true);
    return *slot;
}

void release_shadow_resources(const render::Device* device) {
    auto& cache = shadow_cache();
    if (auto it = cache.find(device->serial()); it != cache.end()) {
        delete it->second;
        cache.erase(it);
    }
}

const bool shadow_cleanup_registered = (gfx::register_device_cleanup(release_shadow_resources), true);
#endif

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

#if NFSU_D3D9
CarScene CarScene::from_device(IDirect3DDevice9* device) {
    CarScene s;
    device->GetTransform(D3DTS_VIEW, reinterpret_cast<D3DMATRIX*>(&s.view));
    device->GetTransform(D3DTS_PROJECTION, reinterpret_cast<D3DMATRIX*>(&s.projection));
    return s;
}
#endif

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
    // Radmatrix (im Spiel aus dem Fahrzeug, FUN_0042a120): Drehung um die Radachse y, dann Lenkung um z, Nabe mit
    // Einfederung. Render nullt deren y-Verschiebung und schiebt danach um den Querversatz.
    const float cs = std::cos(pose.spin), ss = std::sin(pose.spin);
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
    return piece.local * wheel * translation({0, mount.lateral, 0});
}

CarModel::CarModel(GfxDevice* device, TextureCache& textures, const CarAssembly& assembly)
    : car_(assembly.car),
      ground_offset_(assembly.ground_offset),
      bounds_min_(assembly.bounds_min),
      bounds_max_(assembly.bounds_max),
      shadow_texture_(assembly.shadow_texture),
      shadow_texture_front_end_(assembly.shadow_texture_front_end),
      neon_(assembly.neon),
      wheel_mounts_(assembly.wheel_mounts)
#if NFSU_D3D9
      ,
      program_(make_car_program(device))
#endif
{
    textures.add_all(assembly.textures);
    for (const Solid& s : assembly.solids) meshes_.push_back(std::make_unique<CarMesh>(device, s));
    for (const CarPiece& p : assembly.pieces) pieces_.push_back({meshes_.at(p.solid).get(), p});
    for (const std::string& p : assembly.problems) log_line("Auto %s: %s", car_.c_str(), p.c_str());
}

CarModel::~CarModel() = default;

#if NFSU_D3D9
void CarModel::draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const {
    CarPose pose;
    pose.body = world;
    draw(device, textures, CarScene::from_device(device), pose);
}
#endif

void CarModel::draw(GfxDevice* device, const TextureCache& textures, const CarScene& scene, const CarPose& pose) const {
#if NFSU_D3D9
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&scene.view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&scene.projection));
#endif
    if (scene.shadow) draw_shadow(device, textures, scene, pose);

    // Lichtaufbau einmal je Auto in der Welt (PathB 0x542e40), dann je Teil in dessen Raum (0x542400, 0x542c20).
    const Vec3 forward = scene.forward();
    if (!harmonics_valid_ || harmonics_forward_.x != forward.x || harmonics_forward_.y != forward.y ||
        harmonics_forward_.z != forward.z || harmonics_lighting_ != scene.lighting) {
        harmonics_world_ = studio_harmonics_world(forward, scene.lighting);
        harmonics_forward_ = forward;
        harmonics_lighting_ = scene.lighting;
        harmonics_valid_ = true;
    }
    const Vec3 eye = scene.eye();
    params_.resize(pieces_.size());
    for (size_t i = 0; i < pieces_.size(); ++i) {
        const CarPiece& info = pieces_[i].info;
        const Mat4 local =
            info.wheel >= 0 ? car_wheel_matrix(info, wheel_mounts_[info.wheel], pose.wheels[info.wheel]) : info.local;
        CarDrawParams& p = params_[i];
        p.world = local * pose.body;
        p.view = scene.view;
        p.projection = scene.projection;
        const Mat4 frame = rigid(p.world);
        p.rig.harmonic = sh_to_local(harmonics_world_, frame);
        p.rig.local_eye = local_eye_position(frame, eye);
        p.reflections = scene.environment != nullptr;
    }
#if NFSU_D3D9
    begin_car_pass(device, *program_, scene.environment ? scene.environment->texture() : nullptr);
#else
    const render::StateSnapshot saved = device->save_state();
    begin_car_pass(device, scene.environment ? scene.environment->texture() : nullptr);
#endif
    // Undurchsichtig vor durchsichtig (eigene Reihenfolge; die Warteschlange des Spiels sortiert nach Effekt und
    // Textur).
    for (bool translucent : {false, true})
        for (size_t i = 0; i < pieces_.size(); ++i)
            pieces_[i].mesh->draw(device, textures, params_[i], pieces_[i].info.looks, translucent);
    end_car_pass(device);
#if !NFSU_D3D9
    device->restore_state(saved);
#endif
}

void CarModel::draw_shadow(GfxDevice* device, const TextureCache& textures, const CarScene& scene,
                           const CarPose& pose) const {
    const bool front_end = scene.lighting == CarLightingScene::FrontEnd;
    // Ohne Schattentextur kein Schatten: 0x56ac62 sucht sie ohne Ersatz, Render springt bei 0 vorbei (0x56f22f).
    const uint32_t hash = front_end ? shadow_texture_front_end_ : shadow_texture_;
    const bool shadow = textures.drawable(hash);
    const bool neon = neon_.texture != 0 && textures.drawable(neon_.texture);
    if (!shadow && !neon) return;
    // Höhe über dem Boden (im Spiel aus der Bodenabfrage) ist hier 0: Auto steht (vermutet für Sprünge).
    const float lift = 0.0f;
    const float grow = kShadowHeightGrowth * lift + 1.0f;
    const float sx = (front_end ? kShadowScaleXFrontEnd : kShadowScaleXInGame) * grow;
    const float sy = (front_end ? kShadowScaleYFrontEnd : kShadowScaleYInGame) * grow;
    const float x0 = bounds_min_.x * sx, x1 = bounds_max_.x * sx;
    const float y0 = bounds_min_.y * sy, y1 = bounds_max_.y * sy;
    const float up = std::min(std::max(pose.body.m[2][2], 0.0f), 1.0f);
    const int alpha = std::min(
        254,
        std::max(0, static_cast<int>(up * (1.0f - lift) * (front_end ? kShadowAlphaFrontEnd : kShadowAlphaInGame))));
    const uint32_t color = (uint32_t(alpha) << 24) | 0x808080u;

    ShadowVertex v[16];
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) {
            const int k = j * 4 + i;
            // Gitterpunkt in Autokoordinaten, Boden unter dem Auto bei z = -Bodenabstand (statt Bodenabfrage).
            const Vec3 local = {x0 + (x1 - x0) * i / 3.0f, y0 + (y1 - y0) * j / 3.0f, -ground_offset_};
            Vec3 p = transform_point(local, pose.body);
            if (front_end) {
                p.z = kShadowFloorFrontEnd;
            } else if (scene.ground) {
                // Render 0x56ee20: GroundQuery__FindSurfaceBelow 0x440a40 per grid point, so the shadow
                // follows slopes and does not sink under the road when the body rolls/bounces.
                GroundHit hit;
                p.z = scene.ground->query(p, hit) ? hit.height + kShadowLiftInGame : p.z + kShadowLiftInGame;
            } else {
                p.z += kShadowLiftInGame;
            }
            if ((((k >> 1) ^ k) & 5) == 5) p.z += kShadowInnerLift;
            v[k] = {p.x, p.y, p.z, color, float(i) / 3.0f, float(j) / 3.0f};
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

#if NFSU_D3D9
    // world.efx (Technik world_fixed): Farbe und Alpha = Textur * Vertexfarbe * 2, Alphablending, ohne Tiefenschreiben.
    DWORD saved[8];
    const D3DRENDERSTATETYPE states[8] = {D3DRS_LIGHTING,        D3DRS_ALPHABLENDENABLE, D3DRS_ZWRITEENABLE,
                                          D3DRS_SRCBLEND,        D3DRS_DESTBLEND,        D3DRS_CULLMODE,
                                          D3DRS_ALPHATESTENABLE, D3DRS_ZENABLE};
    for (int i = 0; i < 8; ++i) device->GetRenderState(states[i], &saved[i]);
    DWORD stage[6];
    const D3DTEXTURESTAGESTATETYPE stage_states[6] = {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
                                                      D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2};
    for (int i = 0; i < 6; ++i) device->GetTextureStageState(0, stage_states[i], &stage[i]);
    DWORD addr_u, addr_v;
    device->GetSamplerState(0, D3DSAMP_ADDRESSU, &addr_u);
    device->GetSamplerState(0, D3DSAMP_ADDRESSV, &addr_v);

    const Mat4 identity = Mat4::identity();
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&identity));
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE2X);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    // 0x56a130 setzt am Schattentexturobjekt +0x51 = 2 (vermutet Adressmodus CLAMP).
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    if (shadow) {
        device->SetTexture(0, textures.find(hash));
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 16, 18, idx, D3DFMT_INDEX16, v, sizeof(ShadowVertex));
    }
    // Zweiter Durchgang über dasselbe Gitter: Unterbodenlicht (Render 0x56dc30, Schleife über Schatten und Neon).
    const uint32_t glow = neon ? car_neon_argb(neon_, scene.time, up * (1.0f - lift)) : 0;
    if (glow >> 24) {
        for (ShadowVertex& sv : v) sv.color = glow;
        if (neon_.additive) device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        device->SetTexture(0, textures.find(neon_.texture));
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 16, 18, idx, D3DFMT_INDEX16, v, sizeof(ShadowVertex));
    }

    for (int i = 0; i < 8; ++i) device->SetRenderState(states[i], saved[i]);
    for (int i = 0; i < 6; ++i) device->SetTextureStageState(0, stage_states[i], stage[i]);
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, addr_u);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, addr_v);
#else
    const render::StateSnapshot saved = device->save_state();
    CarShadowNativeResources& res = shadow_resources(device);
    float params[16];
    gfx::upload_mat4_row(params, (scene.view * scene.projection).m);
    res.params->update(0, params, sizeof(params));
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Linear);
    auto issue = [&](const ShadowVertex* vertices, render::Texture* texture, bool additive) {
        device->bind_pipeline(additive ? res.additive_pipeline.get() : res.normal_pipeline.get());
        device->set_constant_buffer(0, res.params.get());
        device->set_texture(0, texture, sampler);
        device->draw_indexed_immediate(render::PrimitiveTopology::TriangleList, 16, vertices, sizeof(ShadowVertex), idx,
                                       54, false);
    };
    if (shadow) issue(v, textures.find(hash), false);
    const uint32_t glow = neon ? car_neon_argb(neon_, scene.time, up * (1.0f - lift)) : 0;
    if (glow >> 24) {
        for (ShadowVertex& sv : v) sv.color = glow;
        issue(v, textures.find(neon_.texture), neon_.additive);
    }
    device->restore_state(saved);
#endif
}

}  // namespace nfsu
