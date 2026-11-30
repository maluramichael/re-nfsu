#pragma once
#include <d3d9.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/scenery_lod.h"
#include "assets/track_stream.h"
#include "core/math.h"
#include "gfx/model.h"

namespace nfsu {

class TextureCache;

// Eine Ansicht auf die Stadt.
struct CityView {
    Vec3 eye;
    Vec3 forward;           // normiert, Blickrichtung
    Mat4 view;              // wie an D3DTS_VIEW übergeben
    Mat4 projection;        // wie an D3DTS_PROJECTION übergeben
    float viewport_width = 0;  // Bildpunkte, für die projizierte Größe (Detailstufen)
    uint32_t flags = 0x1a;  // Ansichtsflags, Spieleransicht vorwärts (scene/world_view.h)
    float max_distance = 0; // > 0: zusätzlich nichts zeichnen, dessen Quader weiter weg liegt
};

// Was das letzte draw gezeichnet hat (für Tests und das Protokoll).
struct CityDrawStats {
    int boundary_id = -1;   // Grenzpolygon der Kamera, -1 außerhalb aller
    size_t sections = 0;
    size_t placements = 0;  // gezeichnete Platzierungen
    size_t culled_lod = 0;  // zu klein oder hinter der Kamera (0x445e10)
    size_t culled_frustum = 0;
    size_t culled_mask = 0; // Ansichtsflags (0x445ec0)
    bool sky = false;
};

// Die Stadt einer Strecke aus den STREAM-Dateien, gezeichnet nach den Regeln des Spiels:
//  - Sektionswahl je Kameraposition über die Grenzpolygone (0x446400),
//  - Ansichtsflags je Platzierung, Detailstufe nach projizierter Größe (0x445ec0, 0x445e10),
//  - Sichtpyramide je Platzierungsquader (das Spiel testet über den Hüllbaum 0x34104, gleiches Ergebnis),
//  - Material je Textur (Alphatest, Mischen; 0x40f3d0), kein Rückseiten-Culling (world*.efx),
//  - Himmel SKYDOME eigens zuerst (der Sektionslader 0x4457c0 nimmt ihn aus der Welt, 0x44590b).
// Alle Blöcke, die die Strecke braucht, werden beim Erzeugen geladen (wie der Ladebildschirm, der
// 0x445100 abwartet); nachgeladen und verdrängt wird nicht (offen, siehe docs/module-world_render.md).
class City {
public:
    // Ohne Streckendaten (bisherige Schnittstelle von app/main.cpp): die ganze STREAM-Datei,
    // keine Grenzpolygone, also alle Sektionen außer den Rennüberlagerungen 2601..2699, kein Himmel.
    City(IDirect3DDevice9* device, TextureCache& textures, const std::string& stream_path);

    // Mit Strecke: Region aus GLOBALB.BUN (0x34201), Streamingtabellen aus Tracks/TRACKB<id>.lzc,
    // Blöcke aus Tracks/STREAM<region>.BUN und STREAM<region>_<id>.BUN, Himmel aus TEX<id>TRACK.BIN.
    City(IDirect3DDevice9* device, TextureCache& textures, const std::string& data_dir, int track_id);

    // Setzt D3DTS_VIEW und D3DTS_PROJECTION aus view; sie bleiben danach gesetzt (für das Auto).
    void draw(IDirect3DDevice9* device, const TextureCache& textures, const CityView& view);

    // Bisherige Schnittstelle: Ansicht und Projektion vom Gerät (GetTransform), Spieleransicht vorwärts.
    // max_distance gilt für den nächsten Punkt des Platzierungsquaders.
    void draw(IDirect3DDevice9* device, const TextureCache& textures, Vec3 eye, float max_distance);

    // Grobe Bodenhöhe: Oberkante des flachsten Weltkoordinaten-Stücks (Straße) über p, sonst die
    // Höhe der nächsten Platzierung. Für Kamerastart und Tests, bis die Kollision da ist.
    float height_near(Vec3 p) const;

    // Löschfarbe vor jedem Bild: schwarz (RenderFrame 0x40a76a: Clear(0, 0, 7, esi = 0, 1.0, 0)).
    static D3DCOLOR clear_color() { return D3DCOLOR_XRGB(0, 0, 0); }

    size_t section_count() const { return sections_.size(); }
    size_t model_count() const { return models_.size(); }
    size_t placement_count() const { return placement_count_; }
    size_t missing_texture_count() const { return missing_textures_.size(); }
    const std::vector<uint32_t>& missing_textures() const { return missing_textures_; }
    bool has_track() const { return has_track_; }
    const TrackStream& stream() const { return stream_; }
    const CityDrawStats& last_stats() const { return stats_; }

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
        Vec3 position;  // +0x10, Bezug der Detailstufe auch bei Weltkoordinaten-Stücken
        Vec3 lo, hi;    // Quader in Weltkoordinaten (+0x00, +0x06)
    };
    struct Section {
        int16_t id = 0;
        std::vector<Slot> slots;
        std::vector<Placement> placements;
    };
    struct DrawItem {
        const Model* model;
        const Mat4* world;
    };

    void load_block(IDirect3DDevice9* device, TextureCache& textures, const ChunkFile& file);
    void resolve_models();
    void count_missing_textures(const TextureCache& textures);
    bool section_wanted(int16_t id) const;
    void draw_sky(IDirect3DDevice9* device, const TextureCache& textures, const CityView& view);

    std::unordered_map<uint32_t, std::unique_ptr<Model>> models_;
    std::unordered_map<int16_t, Section> sections_;
    std::vector<int16_t> section_ids_;  // Ladereihenfolge
    MaterialTable materials_;
    TrackStream stream_;
    bool has_track_ = false;
    size_t placement_count_ = 0;
    size_t unsupported_ = 0;
    std::vector<uint32_t> missing_textures_;  // Textur-Hashes ohne Paket

    const Model* sky_ = nullptr;
    Mat4 sky_world_ = Mat4::identity();
    bool sky_found_ = false;

    int last_boundary_ = -1;  // zuletzt gefundenes Polygon zuerst prüfen (0x446fd0 hängt es nach vorn)
    std::vector<DrawItem> items_;
    CityDrawStats stats_;
};

}  // namespace nfsu
