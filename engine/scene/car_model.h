#pragma once
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/car_parts.h"
#include "assets/solid.h"
#include "assets/texture_flags.h"
#include "assets/texture_pack.h"
#include "core/math.h"
#include "gfx/car_lighting.h"
#include "gfx/car_mesh.h"
#include "gfx/gfx_device.h"
#include "gfx/surface_look.h"
#include "scene/car_damage.h"
#include "scene/car_model_detail.h"
#include "scene/car_windows.h"

namespace nfsu {

class CarEnvironment;
class CarMesh;
class GroundSource;
class ShaderProgram;
class TextureCache;

// Gemeinsame Daten aller Autos: Teile-Datenbank, CarTypeInfo und Materialien aus Global/GLOBALB.BUN,
// dazu die geteilten Texturen aus GLOBALB (Fenster, Fahrer, CARBOTTOM, Gitter) und Cars/TEXTURES.BIN
// (Häute der Verkehrsautos, Logos). Einmal laden, für alle Autos benutzen.
class CarCatalog {
public:
    explicit CarCatalog(const std::string& data_dir);

    const std::string& data_dir() const { return data_dir_; }
    const CarPartDatabase& parts() const { return parts_; }
    const std::vector<CarTypeInfo>& cars() const { return cars_; }
    const CarTypeInfo& car(const std::string& name) const;  // wirft bei unbekanntem Namen
    const CarMaterial* material(uint32_t hash) const;       // nullptr, wenn unbekannt
    const std::vector<CarMaterial>& materials() const { return materials_; }

    // Lädt die geteilten Texturen in den Cache. Einmal je TextureCache aufrufen, vor dem ersten CarModel.
    void upload_textures(TextureCache& textures) const;
    bool has_texture(uint32_t hash) const { return alpha_.count(hash) != 0; }
    // Geteilte Textur (z. B. die Hautvorlage DUMMY_SKIN1), nullptr, wenn es sie nicht gibt.
    const TextureImage* shared_texture(uint32_t hash) const {
        for (const TextureImage& t : textures_)
            if (t.hash == hash) return &t;
        return nullptr;
    }
    // Alpha-Angaben einer geteilten Textur (TPK-Record +0x55/+0x56); leer, wenn unbekannt.
    TextureAlpha texture_alpha(uint32_t hash) const;

private:
    std::string data_dir_;
    CarPartDatabase parts_;
    std::vector<CarTypeInfo> cars_;
    std::vector<CarMaterial> materials_;
    std::unordered_map<uint32_t, size_t> material_index_;
    std::vector<TextureImage> textures_;
    std::unordered_map<uint32_t, TextureAlpha> alpha_;
};

struct CarOptions {
    int lod = 0;                           // Detailstufe 0 = A .. 3 = D
    std::string paint = kDefaultCarPaint;  // Name eines Lackteils (Slot 30) im Stringpool der Teile-Datenbank
    std::string rim;                       // Felge aus Cars/WHEELS über ihr Solid ohne LOD-Buchstaben, z. B.
                                           // "BBS_STYLE01_17_23" (Teil "BBS CH 17"); leer = Serienrad
    bool brake_lights = false;             // Bremslichter an (FUN_0056cae0: beim Bremsen _ON statt _OFF)
    // Brake discs (Cars/BRAKES, slot 16): 0 the stock disc every ride has (0x57d340), 1..3 the part of the brake
    // upgrade (0x504550). A preset part in `parts` replaces it.
    int brake_level = 0;
    // Engine bay visual part (slot 12) of the engine upgrade level, 0 = stock. It follows the engine tuning.
    int engine_level = 0;
    int traffic_skin = 1;  // Verkehrsautos: <AUTO>_SKIN1..8 aus Cars/TEXTURES.BIN
    // Teile eines Presets (assets/car_presets.h) oder aus der Garage (game/car_customization.h): (Slot, Teilhash
    // CarPart +8), dazu Scheibentönung (115), Neon (116) und die Teilefarben (37..41). Ersetzt Serienteil, paint und
    // rim für Geometrie-Slots und den Lack (0x4b26f0) und bestimmt Aufkleber und Vinyls (assets/car_livery.h). Nennt
    // Slot 30 einen Hash ohne Teil, bleibt der Tuner unlackiert wie im Spiel (Haut DUMMY_SKIN1, Material DEFAULT).
    std::vector<std::pair<uint8_t, uint32_t>> parts;
};

// Materialkonstanten für car.efx aus einem Material-Record wie 0x40fae0 (vor der Flag-Regel).
// Ohne Material (Gruppe mit Materialindex 0xff) nimmt das Spiel ein Vorgabematerial (Zeiger 0x6f3df0, nicht gelesen);
// hier: DiffuseMin 1, sonst 0 (vermutet).
CarMaterialConstants car_material_constants(const CarMaterial* material);

// Ein platziertes Solid: Matrix Teil -> Auto (Zeilenvektor wie D3D) und je Mesh-Gruppe das Aussehen.
// Räder: local ist nur der feste Teil (Breite, Spiegelung der Seite); Nabe, Lenkung, Drehung und Federweg kommen beim
// Zeichnen dazu (CarModel::wheel_matrix).
struct CarPiece {
    size_t solid = 0;  // Index in CarAssembly::solids
    CarSlot slot = CarSlot::Base;
    Mat4 local = Mat4::identity();
    int wheel =
        -1;  // 0..3 für Räder (Reihenfolge wie CarTypeInfo: vorn links, vorn rechts, hinten rechts, hinten links)
    std::vector<SurfaceLook> looks;
    std::vector<PaneLooks> panes;
};

// Befestigung eines Rads am Auto (CarTypeInfo und Render 0x56dc30, Schleife ab 0x56e8xx).
struct CarWheelMount {
    Vec3 hub;                 // Nabe: x und z, y bleibt 0 (Render nullt die y-Verschiebung der Radmatrix)
    float lateral = 0;        // Querversatz nach der Radmatrix (Spur und halbe Breite)
    float brake_lateral = 0;  // the same for the brake disc, which also does not turn with the wheel
};

// Unterbodenlicht aus dem Neonteil (Slot 116): Farbe r, g, b, a aus RED/GREEN/BLUE/ALPHA und der zweite Wert aus
// RED2.. , zwischen denen es pulsiert (CarRenderInfo 0x56a130, Render 0x56f061..0x56f17a).
struct CarNeon {
    uint32_t texture = 0;  // <AUTO>_NEON, 0 = keins
    std::array<int, 4> colour{};
    std::array<int, 4> colour2{};
    bool additive = false;  // Mischart der Textur (TPK +0x56 == 2)
};

// ARGB des Unterbodenlichts zur Zeit time (Sekunden), fade = Schattenfaktor (Neigung), 0 = unsichtbar.
uint32_t car_neon_argb(const CarNeon& neon, float time, float fade);

// Ein fertig zusammengesetztes Auto, nur CPU-Daten (ohne Gerät testbar).
struct CarAssembly {
    std::string car;
    bool traffic = false;
    float ground_offset = 0;           // Fahrzeugursprung liegt so weit über dem Boden (Radius minus Nabenhöhe)
    Vec3 bounds_min, bounds_max;       // Hüllquader aller Teile in Autokoordinaten, um 0.1 erweitert (0x56a130)
    std::vector<Vec3> shadow_outline;  // 2D-Hülle des Autos in Autokoordinaten für den hochwertigen Schatten (Stufe 2)
    std::vector<Solid> solids;
    std::vector<CarPiece> pieces;
    std::array<CarWheelMount, 4> wheel_mounts{};
    std::vector<TextureImage> textures;      // eigenes Paket, erzeugte Lackhaut, Felgen- und Kennzeichenpakete
    std::vector<uint32_t> missing_textures;  // nach der Umleitung in keinem geladenen Paket
    std::vector<std::string> problems;       // fehlende Teileordner oder Marker, lesbar
    // Teile, deren Solid-Hashes in keiner Datei stehen (z. B. Serienspoiler vieler Autos). Das Spiel zeichnet dort
    // ebenfalls nichts: CarRenderInfo 0x56a130 bekommt von Solid_FindInAllLists 0x540680 dann 0.
    std::vector<std::string> absent_parts;
    uint32_t shadow_texture = 0;  // <AUTO>_SHADOWIG (Rennen) bzw. _SHADOWFE (Frontend), 0x56a130
    uint32_t shadow_texture_front_end = 0;
    CarNeon neon;
    BreakablePlaces breakable;  // for CarDamage
};

// Baut ein Serienauto aus der Teile-Datenbank. Wirft bei unbekanntem Auto oder Lack-/Felgennamen.
CarAssembly assemble_car(const CarCatalog& catalog, const std::string& car, const CarOptions& options = CarOptions());

// Zustand eines Rads, geliefert von der Fahrdynamik (im Spiel kommen die Radmatrizen aus dem Fahrzeug, FUN_0042a120
// kopiert sie für DrawRaceCarList 0x571050). Achsen: Lenkung um z (positiv = nach links), Drehung um die Radachse y
// (positiv = rollt vorwärts), Einfederung nach oben in Metern (positiv = Rad näher an der Karosserie). Eigene
// Schnittstelle, die Bedeutung der Werte im Spiel ist nicht gelesen.
struct CarWheelPose {
    float steer = 0;
    float spin = 0;
    float compression = 0;
};

struct CarPose {
    Mat4 body = Mat4::identity();  // Auto -> Welt (Zeilen vorn, links, oben, Position)
    std::array<CarWheelPose, 4> wheels{};
};

// Was je Bild für alle Autos gleich ist.
struct CarScene {
    Mat4 view = Mat4::identity();
    Mat4 projection = Mat4::identity();
    // Lichttabelle: Frontend (Garage, Spielzustand 3) oder Rennen (CarRender_LitBodyPathB 0x542e40).
    CarLightingScene lighting = CarLightingScene::InGame;
    // Umgebungs-Cubemap; nullptr = Grafikstufe 0 ([0x700e74] = 0): Envmap-Terme 0 (0x40fae0).
    const CarEnvironment* environment = nullptr;
    // Ground under the car for the in-game shadow (TrackCollision; nullptr = flat plane below the car).
    const GroundSource* ground = nullptr;
    // Street lamps of the track; nullptr = studio lights only (garage).
    const LightTree* lamps = nullptr;
    int shadow = 2;  // Car Shadow [0x700e7c]: 0 off, 1 blob, 2 with the SHADOWRAMP outline (Render 0x56dc30)
    float time = 0;  // Sekunden, für das pulsierende Neon

    Vec3 eye() const;      // Kameraposition in der Welt
    Vec3 forward() const;  // Blickrichtung in der Welt
};

// Matrix Rad -> Auto: fester Teil (Breite, Seite) * Radmatrix (Drehung, Lenkung, Nabe) * Querversatz.
// Reihenfolge wie Render 0x56dc30: Skalier-/Versatzmatrix * Spiegelung * Radmatrix (y = 0) * Querversatz * Auto.
Mat4 car_wheel_matrix(const CarPiece& piece, const CarWheelMount& mount, const CarWheelPose& pose);

// Ein Auto auf der GPU.
class CarModel {
public:
    // Lädt die Texturen der Assembly in den Cache (die geteilten über CarCatalog::upload_textures).
    CarModel(GfxDevice* device, TextureCache& textures, const CarAssembly& assembly);
    ~CarModel();
    CarModel(const CarModel&) = delete;
    CarModel& operator=(const CarModel&) = delete;

    // Zeichnet erst Schatten, dann alle undurchsichtigen, dann alle durchsichtigen Gruppen mit car.efx.
    // Setzt die Zustände danach zurück.
    void draw(GfxDevice* device, const TextureCache& textures, const CarScene& scene, const CarPose& pose) const;

    // Only the opaque triangles, with the pipeline that is bound. Calls place with the world matrix of every part.
    void draw_shape(GfxDevice* device, const CarPose& pose, const std::function<void(const Mat4& world)>& place) const;

    // Broken panes, lost mirrors and plates (car_windows.cpp).
    void set_damage(const DamageStages& damage);

    const std::string& car() const { return car_; }
    float ground_offset() const { return ground_offset_; }

private:
    struct Piece {
        const CarMesh* mesh;
        CarPiece info;
        bool lost = false;  // broken off, not drawn
    };
    Mat4 piece_world(const CarPiece& piece, const CarPose& pose) const;
    void draw_shadow(GfxDevice* device, const TextureCache& textures, const CarScene& scene, const CarPose& pose) const;
    void draw_shadow_batch(GfxDevice* device, const TextureCache& textures, const CarScene& scene,
                           car_model_detail::ShadowVertex* v, const uint16_t* idx, bool shadow, bool neon, float up,
                           uint32_t hash, const car_model_detail::ShadowVertex* ramp = nullptr,
                           uint32_t ramp_vertices = 0, const uint16_t* ramp_idx = nullptr, uint32_t ramp_indices = 0,
                           uint32_t ramp_hash = 0) const;

    std::string car_;
    float ground_offset_ = 0;
    Vec3 bounds_min_, bounds_max_;
    std::vector<Vec3> shadow_outline_;
    uint32_t shadow_texture_ = 0, shadow_texture_front_end_ = 0;
    CarNeon neon_;
    std::array<CarWheelMount, 4> wheel_mounts_{};
    std::vector<std::unique_ptr<CarMesh>> meshes_;
    std::vector<Piece> pieces_;
    DamageStages damage_;
    mutable std::vector<CarDrawParams> params_;
};

}  // namespace nfsu
