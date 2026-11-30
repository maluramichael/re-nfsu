#include "scene/car_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/solid_markers.h"
#include "assets/texture_flags.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "gfx/car_mesh.h"
#include "gfx/texture_cache.h"

namespace nfsu {
namespace {

// Materialhashes, die Render 0x56dc30 je Auto ersetzt (Caliko06 car_assets.md Abschnitt 3, Schritt 2).
constexpr uint32_t kCarSkinMaterial = 0xd6d6080a;     // "CARSKIN" -> Lack aus Slot 30
constexpr uint32_t kWindshieldMaterial = 0x471a1dca;  // "WINDSHIELD" -> Tönung aus Slot 115

// Rad: Render 0x56dc30 skaliert das Rad-Solid in y mit Breite / 0.184 (Speed.exe 0x6f1ccc) und verschiebt es um
// -Breite * 0.5 (0x6f1cc8); die Radmitte liegt bei Spur - Vorzeichen * Breite / 2 (Dekompilat
// decomp_0x54c000_0x5f1800.c, Schleife ab Zeile 25068, Spur aus FUN_0056c250, Breite aus CarTypeInfo+0x134).
constexpr float kWheelModelWidth = 0.184f;

// Pseudo-Autos der geteilten Teile (Autohash der Records = bStringHash des Ordnernamens unter Cars/).
const char* const kSharedPartDirs[] = {"WHEELS", "PLATES", "BRAKES"};

// Fensterflächen: Schlüssel im Solid -> Textur bei Schadensstufe 0. CarRenderInfo 0x56a130 legt die Schlüssel an,
// FUN_0056ca60 setzt die Werte aus den Tabellen 0x6f1b48 (WINDOW, WINDOW_DAMAGE0..2) und 0x6f1b58 (WINDOW2, ...).
const char* const kWindowKeys[] = {"WINDOW_FRONT", "WINDOW_REAR", "WINDOW_LEFT_FRONT",
                                   "WINDOW_LEFT_REAR", "WINDOW_RIGHT_FRONT", "WINDOW_RIGHT_REAR"};
// Zweite Fenstergruppe (Einträge 0x1ff..0x213 in 0x56a130); Namen nicht aufgelöst, nur die Hashes sind belegt.
constexpr uint32_t kWindow2Keys[] = {0x90e09671, 0x13ee21f2, 0xd689a31b, 0xb8f3415c, 0x2433df4e, 0xf95d432f};

// Marker, an denen 0x56a130 Teile anhängt.
constexpr uint32_t kExhaustMarkers[] = {marker_hash::Exhaust,       marker_hash::LeftExhaust,
                                        marker_hash::RightExhaust,  marker_hash::CentreExhaust,
                                        marker_hash::ExhaustLeft,   marker_hash::ExhaustRight};
constexpr uint32_t kPlateMarkers[] = {marker_hash::RearLicensePlate, marker_hash::LicensePlateRear};

// Fixed-Function-Ersatz für car.efx: Anteil des Glanzes und der Spiegelung (Annahme, auf Sicht eingestellt).
constexpr float kSpecularScale = 0.25f;
constexpr float kReflectionScale = 0.35f;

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
Mat4 turn_around_z() { return scaling(-1, -1, 1); }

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

Vec3 clamp01(Vec3 v) {
    auto c = [](float f) { return std::min(std::max(f, 0.0f), 1.0f); };
    return {c(v.x), c(v.y), c(v.z)};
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

// Lackhaut für <AUTO>_SKIN1: liegt in keinem Paket, das Spiel setzt sie zur Laufzeit zusammen (car_assets.md Abschnitt 5,
// Ablauf NICHT belegt). Ersatz: Lackfarbe aus den Attributen RED/GREEN/BLUE des Lackteils (GetPartColor 0x4d77a0),
// darüber <AUTO>_DOORLINE mit seinem Alpha (Record +0x56 = 1, also eine Überlagerung; gleicher UV-Atlas wie SKIN1).
TextureImage make_paint_skin(const std::string& name, uint32_t r, uint32_t g, uint32_t b, const TextureImage* doorline) {
    TextureImage skin;
    skin.name = name;
    skin.pack = "erzeugt";
    skin.hash = string_hash(skin.name);
    skin.format = PixelFormat::A8R8G8B8;
    if (!doorline || doorline->format != PixelFormat::A8R8G8B8) {
        skin.width = skin.height = 4;
        skin.mip_count = 1;
        for (int i = 0; i < 16; ++i)
            skin.pixels.insert(skin.pixels.end(), {uint8_t(b), uint8_t(g), uint8_t(r), 255});
        return skin;
    }
    skin.width = doorline->width;
    skin.height = doorline->height;
    skin.mip_count = doorline->mip_count;
    skin.pixels.resize(doorline->pixels.size());
    const uint8_t paint[3] = {uint8_t(b), uint8_t(g), uint8_t(r)};  // B G R wie A8R8G8B8 im Speicher
    for (size_t i = 0; i + 4 <= doorline->pixels.size(); i += 4) {
        const uint32_t a = doorline->pixels[i + 3];
        for (int k = 0; k < 3; ++k)
            skin.pixels[i + k] = uint8_t((paint[k] * (255 - a) + doorline->pixels[i + k] * a + 127) / 255);
        skin.pixels[i + 3] = 255;
    }
    return skin;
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
        collect_textures();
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
    }

    void remap(uint32_t from, uint32_t to) { texture_remap_[from] = to; }

    void build_texture_remap() {
        const std::string car = info_.name;
        // Lackhaut je Auto und Lack unter eigenem Hash, damit zwei gleiche Autos mit verschiedenem Lack sich nicht
        // gegenseitig umfärben (der TextureCache überschreibt gleiche Hashes).
        if (paint_) {
            skin_name_ = car + "_SKIN1_" + paint_->name;
            remap(string_hash(car + "_SKIN1"), string_hash(skin_name_));
        }
        if (info_.is_traffic() && options_.traffic_skin > 1)
            remap(string_hash(car + "_SKIN1"), string_hash(car + "_SKIN" + std::to_string(options_.traffic_skin)));
        for (const char* key : kWindowKeys) remap(string_hash(key), string_hash("WINDOW"));
        for (uint32_t key : kWindow2Keys) remap(key, string_hash("WINDOW2"));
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

    void build_material_remap() {
        if (paint_) {
            uint32_t m = 0;
            if (!paint_->attribute(car_attr::Material, m))
                throw std::runtime_error("Lack '" + paint_->name + "' ohne Materialattribut 0x6ba02c05");
            material_remap_[kCarSkinMaterial] = m;
        }
        // Scheibentönung (Slot 115) ist kein Serienteil: WINDSHIELD bleibt WINDSHIELD (0x56a130, Vorgabe 0x471a1dca).
        material_remap_[kWindshieldMaterial] = kWindshieldMaterial;
    }

    uint32_t mapped_texture(uint32_t hash) const {
        auto it = texture_remap_.find(hash);
        return it != texture_remap_.end() ? it->second : hash;
    }

    bool texture_known(uint32_t hash) const {
        if (catalog_.has_texture(hash)) return true;
        if (!skin_name_.empty() && hash == string_hash(skin_name_)) return true;  // wird erzeugt
        for (const auto& s : sources_)
            if (s.second.alpha.count(hash)) return true;
        return false;
    }

    TextureAlpha texture_alpha(uint32_t hash) const {
        for (const auto& s : sources_) {
            auto it = s.second.alpha.find(hash);
            if (it != s.second.alpha.end()) return it->second;
        }
        return catalog_.texture_alpha(hash);
    }

    SurfaceLook look_for(const Solid& solid, const MeshGroup& g) {
        SurfaceLook look;
        const uint32_t raw_tex = g.texture_slot < solid.texture_hashes.size() ? solid.texture_hashes[g.texture_slot] : 0;
        look.texture = mapped_texture(raw_tex);
        if (look.texture && !texture_known(look.texture) &&
            std::find(out_.missing_textures.begin(), out_.missing_textures.end(), look.texture) ==
                out_.missing_textures.end())
            out_.missing_textures.push_back(look.texture);
        const TextureAlpha alpha = texture_alpha(look.texture);
        look.translucent = alpha.blend != 0;
        look.alpha_test = alpha.usage == 1;

        uint32_t mat_hash = 0;
        if (g.material_slot != 0xff && g.material_slot < solid.material_hashes.size())
            mat_hash = solid.material_hashes[g.material_slot];
        auto mr = material_remap_.find(mat_hash);
        if (mr != material_remap_.end()) mat_hash = mr->second;
        // Ohne Material nimmt das Spiel ein Vorgabematerial (PTR_DAT_006f3df0); hier: weiß, ohne Glanz.
        if (const CarMaterial* m = catalog_.material(mat_hash)) {
            const Vec3 mid = clamp01(m->diffuse_min + m->diffuse_range * 0.5f);
            look.ambient = mid;
            look.diffuse = mid;
            look.specular = clamp01((m->specular_min + m->specular_range * 0.5f) * kSpecularScale);
            look.specular_power = std::max(1.0f, m->specular_power * 1.1f);  // globaler Faktor [0x7070d4] = 1.1
            look.reflection = clamp01((m->envmap_min + m->envmap_range * 0.5f) * kReflectionScale);
            look.alpha = std::min(std::max(m->alpha, 0.0f), 1.0f);
        }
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

    void add_piece(const Solid& s, CarSlot slot, const Mat4& local) {
        if (!CarMesh::supports(s)) {
            out_.problems.push_back(s.name + ": Vertexformat nicht 36 Byte");
            return;
        }
        CarPiece p;
        p.solid = add_solid(s);
        p.slot = slot;
        p.local = local;
        for (const MeshGroup& g : s.groups) p.looks.push_back(look_for(s, g));
        out_.pieces.push_back(std::move(p));
    }

    static bool placed_elsewhere(int slot) {
        // Render 0x56dc30 zeichnet 0xf..0x12 nicht im Slot-Durchlauf: Auspuff und Kennzeichen an Markern,
        // Bremse und Rad je Rad mit eigener Matrix.
        return slot >= static_cast<int>(CarSlot::Exhaust) && slot <= static_cast<int>(CarSlot::LicensePlate);
    }

    void place_body_parts() {
        for (int s = 0; s < kGeometrySlotCount; ++s) {
            if (!slots_[s] || placed_elsewhere(s)) continue;
            // Spiegel (3, 4) zeichnet Render nur bis LOD B.
            const bool mirror = s == static_cast<int>(CarSlot::LeftMirror) || s == static_cast<int>(CarSlot::RightMirror);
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
        const bool wide = slots_[static_cast<int>(CarSlot::WideBody)] != nullptr;
        for (const CarWheel& w : info_.wheels) {
            const float width = w.width != 0 ? w.width : kWheelModelWidth;
            const float track = wide ? w.wide_track : w.track;
            const float side = track >= 0 ? 1.0f : -1.0f;
            Mat4 local = scaling(1, width / kWheelModelWidth, 1) * translation({0, -width * 0.5f, 0});
            // Das Rad-Solid hat die Felgenseite bei y = 0 und die Rückwand (PLAINNOTHING/TIREBACK) bei y = max:
            // so steht es rechts richtig, links wird es um z gedreht (Daten RX7_KIT00_WHEEL_A, TAXI_TIRE_FRONT_A).
            if (side > 0) local = local * turn_around_z();
            // x und z aus der Nabe (Annahme: das Spiel übergibt sie in der Radmatrix), y aus der Spur.
            local = local * translation({w.hub.x, track - side * width * 0.5f, w.hub.z});
            add_piece(*solid, CarSlot::Wheel, local);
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

    void collect_textures() {
        for (auto& s : sources_)
            for (TextureImage& t : s.second.textures) out_.textures.push_back(std::move(t));
        if (paint_) {
            const uint32_t r = paint_->attribute_or(car_attr::Red, 128);
            const uint32_t g = paint_->attribute_or(car_attr::Green, 128);
            const uint32_t b = paint_->attribute_or(car_attr::Blue, 128);
            const TextureImage* doorline = find_texture(out_.textures, string_hash(info_.name + "_DOORLINE"));
            out_.textures.push_back(make_paint_skin(skin_name_, r & 0xff, g & 0xff, b & 0xff, doorline));
        }
    }

    const CarCatalog& catalog_;
    const CarTypeInfo& info_;
    CarOptions options_;
    CarAssembly out_;
    std::unordered_map<uint32_t, PartSource> sources_;  // Autohash -> Ordner
    std::array<const CarPart*, kGeometrySlotCount> slots_{};
    const CarPart* paint_ = nullptr;
    std::string skin_name_;  // erzeugte Lackhaut "<AUTO>_SKIN1_<LACK>", leer bei Verkehrsautos
    std::unordered_map<uint32_t, uint32_t> texture_remap_;
    std::unordered_map<uint32_t, uint32_t> material_remap_;
    std::unordered_map<uint32_t, size_t> solid_index_;
    std::vector<uint32_t> marker_solids_;
};

}  // namespace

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

void CarCatalog::upload_textures(TextureCache& textures) const { textures.add_all(textures_); }

TextureAlpha CarCatalog::texture_alpha(uint32_t hash) const {
    auto it = alpha_.find(hash);
    return it != alpha_.end() ? it->second : TextureAlpha();
}

CarAssembly assemble_car(const CarCatalog& catalog, const std::string& car, const CarOptions& options) {
    return Builder(catalog, car, options).build();
}

CarModel::CarModel(IDirect3DDevice9* device, TextureCache& textures, const CarAssembly& assembly)
    : car_(assembly.car), ground_offset_(assembly.ground_offset) {
    textures.add_all(assembly.textures);
    for (const Solid& s : assembly.solids) meshes_.push_back(std::make_unique<CarMesh>(device, s));
    for (const CarPiece& p : assembly.pieces) pieces_.push_back({meshes_.at(p.solid).get(), p.local, p.looks});
    for (const std::string& p : assembly.problems) log_line("Auto %s: %s", car_.c_str(), p.c_str());
}

CarModel::~CarModel() = default;

void CarModel::draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const {
    for (bool translucent : {false, true}) {
        begin_car_pass(device, translucent);
        for (const Piece& p : pieces_) p.mesh->draw(device, textures, p.local * world, p.looks, translucent);
    }
    end_car_pass(device);
}

}  // namespace nfsu
