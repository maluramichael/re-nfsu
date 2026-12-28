#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/car_parts.h"
#include "assets/light_tree.h"
#include "assets/scenery_flares.h"
#include "assets/scenery_lod.h"
#include "assets/street_props.h"
#include "assets/texture_material.h"
#include "assets/track_stream.h"
#include "core/math.h"
#include "gfx/color.h"
#include "gfx/gfx_device.h"
#include "gfx/model.h"
#include "scene/city_detail.h"
#include "scene/skinned_figure.h"
#include "scene/world_effects.h"
#include "scene/world_pack.h"
#include "scene/world_view.h"

namespace nfsu {

class TextureCache;
class WorldShaders;

using CastPlacer = std::function<void(const Mat4& world)>;

// Eine Ansicht auf die Stadt.
struct CityView {
    Vec3 eye;
    Vec3 forward;  // normiert, Blickrichtung
    Mat4 view;     // row vectors, as the original hands them to Direct3D
    Mat4 projection;
    float viewport_width = 0;  // Bildpunkte, für die projizierte Größe (Detailstufen) und Flares
    float focal() const { return projection.m[0][0] * viewport_width * 0.5f; }  // 0x40dcb0
    uint32_t flags = 0x1a;   // Ansichtsflags, Spieleransicht vorwärts (scene/world_view.h)
    float max_distance = 0;  // > 0: zusätzlich nichts zeichnen, dessen Quader weiter weg liegt
    bool sky = true;         // the rear view mirror draws none (0x409580 queues it for the player view only)

    // Grafikoptionen des Spiels, Standard Stufe 3 (alles an).
    WorldRenderOptions options;
    // Sekunden für UV-Verschiebung und Texturanimation, vom Aufrufer aus der Zeitquelle (core/frame_clock.h).
    float time = 0;
    // Weltmatrix des Spielerautos (Zeilen vorn, links, oben, Position wie Vehicle::world_matrix). Ohne Auto
    // kein Scheinwerfer (im Spiel schaltet 0x408410 Ansicht 8 nur im Rennen mit Spieleransicht ein).
    const Mat4* headlight_car = nullptr;
    // Bei road_reflection >= 2 zeichnet das Spiel die Autos auch in die Spiegelung (0x409580: RenderFrame_DrawCars,
    // DrawShowcaseCarList für Ansicht 0x7405e0). Wird aufgerufen, während das Spiegelziel gebunden ist;
    // die Weltmatrix spiegelt man mit reflected_placement_matrix.
    std::function<void(GfxDevice*)> draw_reflected_cars;
    // Autos der Spieleransicht. RenderFrameMain 0x409580 zeichnet sie nach der Welt und vor den Lampen-Flares;
    // gesetzt ruft draw sie an dieser Stelle. Ohne Rückruf
    // zeichnet der Aufrufer die Autos nach draw, dann liegen sie über den Flares.
    std::function<void(GfxDevice*)> draw_cars;
    // Set: draws the cars that stand in the headlights into the picture of their shadows (enhanced look). Calls place
    // with the world matrix of each part before it draws the part.
    std::function<void(GfxDevice*, const CastPlacer& place)> cast_cars;
    // People with bones, in this view and in its reflection on the road (0x592100). Not into the sides of the cube map.
    const std::vector<SkinnedFigure>* figures = nullptr;
    // Set: draws the lamp flares of the player view through it (RaceEffects::flare_layer, light streaks 0x409b70).
    std::function<void(const std::function<void()>&)> flare_layer;
};

// Was das letzte draw gezeichnet hat (für Tests und das Protokoll).
struct CityDrawStats {
    int boundary_id = -1;  // Grenzpolygon der Kamera, -1 außerhalb aller
    size_t sections = 0;
    size_t placements = 0;  // gezeichnete Platzierungen
    size_t culled_lod = 0;  // zu klein oder hinter der Kamera (0x445e10)
    size_t culled_frustum = 0;
    size_t culled_mask = 0;  // Ansichtsflags (0x445ec0)
    bool sky = false;
    size_t reflected_placements = 0;    // in der Straßenspiegelung gezeichnet
    size_t figures = 0;                 // people of CityView::figures in the player view
    size_t headlight_placements = 0;    // im Scheinwerferkegel (Flag 0x200)
    size_t groups_by_effect[7] = {};    // gezeichnete Gruppen je Effektplatz (WorldEffect)
    size_t groups_without_texture = 0;  // nicht gezeichnet, Textur unbekannt (0x40c910), wie oben alle Durchgänge
    size_t flares = 0;                  // Flare-Vierecke in der Spieleransicht
    size_t reflected_flares = 0;        // Flare-Vierecke in der Spiegelung
};

// Die Stadt einer Strecke aus den STREAM-Dateien, gezeichnet nach den Regeln des Spiels:
//  - Sektionswahl je Kameraposition über die Grenzpolygone (0x446400),
//  - Ansichtsflags je Platzierung, Detailstufe nach projizierter Größe (0x445ec0, 0x445e10),
//  - Sichtpyramide je Platzierungsquader (das Spiel testet über den Hüllbaum 0x34104, gleiches Ergebnis),
//  - Effekt je Mesh (0x40c890, 0x40c910) mit den Shadern aus world*.efx, Material je Textur (0x40f3d0),
//    Gruppen ohne ladbare Textur bleiben unsichtbar (0x53f9b0, 0x40c910),
//  - Straßenspiegelung: eigene Ansicht 320 x 240 mit gleicher Kamera, Ansichtsflags 0x858, Detailstufe 4 und
//    nach unten geklappten Modellen (0x408410, 0x40a890, 0x445ec0); die Straße liest sie in Bildschirmposition,
//  - Scheinwerfer des Spielerautos (Ansicht 8, 0x40a140, 0x4100a0) auf alle Platzierungen in seinem Kegel,
//  - Lampen-Flares der Strecke (0x544f30) in der Spieleransicht und gestreckt in der Spiegelung,
//  - UV-Verschiebung (0x40f3d0) und Texturanimation (0x545ea0),
//  - Himmel SKYDOME eigens zuerst (der Sektionslader 0x4457c0 nimmt ihn aus der Welt, 0x44590b).
// Reihenfolge wie RenderFrameMain 0x409580: Spiegelung, dann Spieleransicht (Welt, dann Flares ohne Tiefe).
// Alle Blöcke, die die Strecke braucht, werden beim Erzeugen geladen (wie der Ladebildschirm, der
// 0x445100 abwartet); nachgeladen und verdrängt wird nicht (offen, siehe docs/module-world_render.md).
class City {
public:
    // Ohne Streckendaten (bisherige Schnittstelle von app/main.cpp): die ganze STREAM-Datei,
    // keine Grenzpolygone, also alle Sektionen außer den Rennüberlagerungen 2601..2699, kein Himmel.
    City(GfxDevice* device, TextureCache& textures, const std::string& stream_path);

    // Mit Strecke: Region aus GLOBALB.BUN (0x34201), Streamingtabellen aus Tracks/TRACKB<id>.lzc,
    // Blöcke aus Tracks/STREAM<region>.BUN und STREAM<region>_<id>.BUN, Himmel aus TEX<id>TRACK.BIN,
    // Lampen-Flares aus TRACKB (0x80135100).
    City(GfxDevice* device, TextureCache& textures, const std::string& data_dir, int track_id);
    ~City();
    City(const City&) = delete;
    City& operator=(const City&) = delete;

    // Leaves target, viewport and state of the device as they were.
    void draw(GfxDevice* device, const TextureCache& textures, const CityView& view);

    // The street props that do not stand as in the file, all others go back to their place. city_props.cpp.
    void pose_props(const std::vector<StreetPropPose>& poses);

    // Grobe Bodenhöhe: Oberkante des flachsten Weltkoordinaten-Stücks (Straße) über p, sonst die
    // Höhe der nächsten Platzierung. Für Kamerastart und Tests, bis die Kollision da ist.
    float height_near(Vec3 p) const;

    // Löschfarbe vor jedem Bild: schwarz (RenderFrame 0x40a76a: Clear(0, 0, 7, esi = 0, 1.0, 0)).
    static Color clear_color() { return color_xrgb(0, 0, 0); }

    size_t section_count() const { return sections_.size(); }
    size_t model_count() const { return models_.size(); }
    size_t placement_count() const { return placement_count_; }
    size_t missing_texture_count() const { return missing_textures_.size(); }
    const std::vector<uint32_t>& missing_textures() const { return missing_textures_; }
    size_t used_texture_count() const { return used_texture_count_; }  // verschiedene Hashes der Szeneriemodelle
    bool has_track() const { return has_track_; }
    const TrackStream& stream() const { return stream_; }
    const LightTree& light_tree() const { return light_tree_; }
    const CityDrawStats& last_stats() const { return stats_; }
    size_t lamp_count() const;
    size_t texture_animation_count() const { return animations_.size(); }
    // Spiegelziel des letzten Bilds (für Bildbelege), nullptr ohne Spiegelung.
    GfxTexture* reflection_texture() const;

private:
    struct Slot {
        uint32_t hashes[6] = {};
        const Model* models[6] = {};
        SlotLod lod;
        float radius = 0;
    };
    struct Placement {
        uint16_t slot = 0;
        uint16_t flags = 0;
        Mat4 world;
        Mat4 reflected;  // 0x445ec0 für Ansichten mit 0x800
        Vec3 position;   // +0x10, Bezug der Detailstufe auch bei Weltkoordinaten-Stücken
        Vec3 lo, hi;     // Quader in Weltkoordinaten (+0x00, +0x06)
    };
    struct Section {
        int16_t id = 0;
        std::vector<Slot> slots;
        std::vector<Placement> placements;
    };
    struct MovedProp {
        int16_t section = 0, index = 0;
        Placement original;
    };
    Placement* find_placement(int16_t section, int16_t index);
    // A figure of CityView::figures in one view.
    struct FigureDraw {
        const SkinnedFigure* figure = nullptr;
        const Model* model = nullptr;
        Mat4 world;            // mirrored for the reflection
        HarmonicCoeffs light;  // in the space of world, like local_eye
        Vec3 local_eye;
    };
    struct DrawItem {
        const Model* model = nullptr;
        const Mat4* world = nullptr;
        bool in_headlight = false;
        const FigureDraw* figure = nullptr;
    };
    struct DrawCommand {
        const Model* model = nullptr;
        const Mat4* world = nullptr;
        const MeshGroup* group = nullptr;
        const TextureMaterial* material = nullptr;
        const WorldPack::ModelRange* packed = nullptr;
        const FigureDraw* figure = nullptr;
        uint32_t texture_hash = 0;
        uint32_t order = 0;     // program, effect and vertex buffer: what costs most to change comes first
        uint32_t sequence = 0;  // keeps the order of equal ones
        WorldEffect effect = WorldEffect::World;
        uint8_t program = 0;
    };
    // Placements of one group that are drawn in one call.
    struct Batch {
        const DrawCommand* first = nullptr;  // and the count - 1 commands behind it
        uint32_t count = 0;
        UvOffset uv;
        uint32_t params = 0;  // place in the arena of the program
        render::Pipeline* pipeline = nullptr;
        GfxTexture* texture = nullptr;
    };
    struct CachedGroup {
        const MeshGroup* group = nullptr;
        const TextureMaterial* material = nullptr;
        uint32_t texture_hash = 0;
        bool blended = false;
        bool drawable = false;
    };
    struct CachedModel {
        WorldEffect base_effect = WorldEffect::World;
        std::vector<CachedGroup> groups;
        WorldPack::ModelRange packed;
    };
    struct Lamp {
        LampFlareInput input;
    };
    struct LampSection {
        int16_t id = 0;
        Vec3 lo, hi;
        std::vector<Lamp> lamps;
    };
    // What the items are drawn for: the road reflection gets no reflection texture, the sky no depth, the shadows of
    // the headlights only a distance.
    enum class DrawKind : uint8_t { World, Reflection, Sky, LampShadow };
    // Was ein Bild über alle Durchgänge braucht.
    struct FrameState {
        const TextureCache* textures = nullptr;
        WorldRenderOptions options;
        Mat4 view_projection;
        bool headlight = false;
        Mat4 headlight_vp;
        GfxTexture* headlight_texture = nullptr;
        GfxTexture* reflection = nullptr;
        float seconds = 0;
        Vec3 eye;
        FlareView flare_view;
        DrawKind kind = DrawKind::World;
    };

    void load_block(GfxDevice* device, TextureCache& textures, const ChunkFile& file);
    void resolve_models();
    void count_missing_textures(const TextureCache& textures);
    void build_group_cache(const TextureCache& textures);
    bool section_wanted(int16_t id) const;
    void load_lamps(const ChunkFile& trackb);
    void collect(const CityView& view, const std::vector<int16_t>& ids, uint32_t flags, bool reflected,
                 const Frustum& frustum, const Frustum* headlight, float focal, std::vector<DrawItem>& out,
                 size_t* culled_mask, size_t* culled_lod, size_t* culled_frustum) const;
    // city_figures.cpp
    void collect_figures(const CityView& view, bool reflected, const Frustum& frustum);
    uint32_t figure_params(const FrameState& f, const DrawCommand& command);
    void draw_items(GfxDevice* device, const FrameState& f, const std::vector<DrawItem>& items, WorldPass pass);
    void collect_reflected(const CityView& view, const std::vector<int16_t>& ids, const Frustum& frustum, float focal);
    static void sort_opaque(std::vector<DrawCommand>& commands);
    void render_commands(GfxDevice* device, const FrameState& f, WorldPass pass);
    Batch make_batch(const FrameState& f, WorldPass pass, size_t begin);
    uint32_t batch_params(const FrameState& f, const Batch& batch);
    void draw_batches(GfxDevice* device, const FrameState& f);
    void draw_lamp_shadow(GfxDevice* device, const CityView& view, const FrameState& f,
                          const std::vector<int16_t>& ids);
    void bind_program_textures(GfxDevice* device, const FrameState& f, int program) const;
    void draw_sky(GfxDevice* device, const FrameState& f, const CityView& view);
    size_t draw_lamp_flares(GfxDevice* device, const FrameState& f, int boundary, int mode);
    void draw_lamp_batches(GfxDevice* device, const FrameState& f, const std::vector<city_detail::FlareVertex>& verts,
                           const std::vector<uint32_t>& textures);
    void draw_renderer(GfxDevice* device, const CityView& view, FrameState& f, const Frustum& frustum,
                       const std::vector<int16_t>& ids, int boundary, float focal);
    void update_texture_animation(float seconds);

    std::unordered_map<uint32_t, std::unique_ptr<Model>> models_;
    std::unordered_map<const Model*, CachedModel> group_cache_;
    std::unordered_map<int16_t, Section> sections_;
    std::vector<MovedProp> moved_props_;
    std::vector<int16_t> section_ids_;  // Ladereihenfolge
    MaterialTable materials_;
    std::vector<CarMaterial> surfaces_;  // of the figures, GLOBALB 0x135200
    TrackStream stream_;
    bool has_track_ = false;
    size_t placement_count_ = 0;
    size_t unsupported_ = 0;
    std::vector<uint32_t> missing_textures_;  // Textur-Hashes ohne Paket
    size_t used_texture_count_ = 0;

    const Model* sky_ = nullptr;
    Mat4 sky_world_ = Mat4::identity();
    bool sky_found_ = false;

    std::unique_ptr<WorldShaders> shaders_;
    WorldPack pack_;
    std::vector<TextureAnimation> animations_;
    std::unordered_map<uint32_t, uint32_t> texture_remap_;  // Texturanimation: Hash -> gezeigter Hash
    std::vector<LampSection> lamp_sections_;
    LightTree light_tree_;

    int last_boundary_ = -1;  // zuletzt gefundenes Polygon zuerst prüfen (0x446fd0 hängt es nach vorn)
    std::vector<DrawItem> items_, reflected_items_, casting_items_;
    std::vector<FigureDraw> figures_, reflected_figures_;
    std::vector<DrawCommand> commands_;
    std::vector<Batch> batches_;
    CityDrawStats stats_;
};

}  // namespace nfsu
