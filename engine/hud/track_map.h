#pragma once
// Minimap der Rennanzeige (TrackMap 0x58e540 / TrackMap::Draw 0x58e810). Kein Modell und kein
// Renderziel: das fertige Bild TRACK<id>_MAP (256 x 256, Tracks/TEX<id>TRACK.BIN) wird je Bild als
// ein gekipptes, perspektivisch projiziertes und auf ein Rechteck beschnittenes Viereck gezeichnet,
// darüber kleine gedrehte Symbole für Startlinie und Autos (ePoly-Weg 0x40be70/0x40bef0).
// Geometrie hier ohne D3D, Zeichnen in TrackMapRenderer.
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/chunk.h"
#include "gfx/gfx_device.h"
#include "gfx/viewport.h"
#include "hud/hud_state.h"

namespace nfsu {
class TextureCache;
}

namespace nfsu::hud {

// Zeile der Modustabelle 0x737850 (Schritt 0x3c, 12 Zeilen), gefüllt von TrackMap::InitModeTable 0x5912b0.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder in der Reihenfolge der Exe-Tabelle (Versatz je Feld)
struct MapModeRow {
    uint16_t tilt = 0;          // +0x00 Kippwinkel um x (Angle16), Matrix_MultiplyRotationX_Angle16 0x40b990
    float focal = 200;          // +0x04 Brennweite der Projektion (0x590dd0)
    float offset_x = 0;         // +0x08 Versatz der Mitte
    float offset_y = 0;         // +0x0c
    float add_x = 0;            // +0x10 Zugabe zur halben Breite des Platzhalters
    float add_y = 0;            // +0x14 Zugabe zur halben Höhe
    float view_x = 1;           // +0x18 Kartenanteil nach vorn (in TRACK_MAP-Einheiten)
    float view_y = 1;           // +0x1c Kartenanteil nach hinten
    bool zoom = false;          // +0x20 Ausschnitt nach Abstand zum verfolgten Auto (0x58f090)
    float icon_size = 0;        // +0x24 Autosymbol
    float start_w = 0;          // +0x28 Startlinie
    float start_h = 0;          // +0x2c
    bool rotate = false;        // +0x30 Karte dreht mit der Kamera (HUD_UpdateRadar 0x58efb0)
    bool follow = false;        // +0x31 Ausschnitt folgt dem Spieler
    bool rotate_icons = false;  // +0x32 Symbole drehen, CAR_MARKERB statt CAR_MARKER
    float alpha = 1;            // +0x34 Faktor auf das Eckalpha des Kartenvierecks (0x58f4a2)
    bool draw = false;          // +0x38 überhaupt zeichnen
    bool frame = false;         // +0x39 MAPBACK/TRACKMAPFRAME (0x58fa50), in allen Zeilen 0
};
const MapModeRow& map_mode_row(int mode);  // 0..11

// TrackMap::SelectMode 0x42e4f0 (ein Spieler, kein Drift): gespeicherter Modus, geprüft gegen die Liste
// 0x6f03d4 = {1, 3, 11, 5, 6}, sonst 1. Modus 1 wird 3, wenn 0x701084 == 0 (im Abbild 1).
int select_map_mode(int saved_mode, bool flag_701084 = true);

constexpr int kMapModeOff = 6;
// The same with two players: the whole track, flat inside the placeholder (list 0x6f03e8 = {7, 6}, drift 0x6f03f0 =
// {8, 6}), or no map.
int select_split_map_mode(int saved_mode, bool drift);

// Kartenrahmen einer Strecke aus der Streckenliste 0x34201 (GLOBALB.BUN, Zeile 0xfc):
// +0x8c X0, +0x90 Y0, +0x94 Kantenlänge S (Meter), +0x98 Drehung, +0x9a Startwinkel, +0x9c Zielwinkel.
struct TrackMapBounds {
    float x0 = 0, y0 = 0, size = 1;
    uint16_t rotation = 0, start_angle = 0, finish_angle = 0;
};
bool load_track_map_bounds(const ChunkFile& globalb, int track_id, TrackMapBounds& out);

// TrackMap::WorldToMap 0x590ad0: u = (x - X0) / S, v = (Y0 - y) / S (Drehmatrix map+0x20 ist die Einheit).
inline void world_to_map(const TrackMapBounds& b, float x, float y, float& u, float& v) {
    u = (x - b.x0) / b.size;
    v = (b.y0 - y) / b.size;
}

// Ecke eines Polygons auf dem 640 x 480-Schirm (Ursprung oben links) mit projektiven Texturkoordinaten
// (u * q, v * q, q mit q = 1 / (Brennweite + z)) und Alphabyte, wie im ePoly von 0x58f090 / 0x58fb10.
struct MapVertex {
    float x = 0, y = 0;
    float uq = 0, vq = 0, q = 1;
    float alpha = 128;
};

// Poly2D::ClipToRect 0x58fb10: Sutherland-Hodgman gegen das Rechteck Mitte +-Halbe des Platzhalters
// (map+0x68..+0x74, ohne Zugaben der Modustabelle), alle Werte linear interpoliert.
std::vector<MapVertex> clip_to_rect(const std::vector<MapVertex>& poly, float x0, float y0, float x1, float y1);

struct MapIcon {
    std::vector<MapVertex> poly;  // schon beschnitten
    uint32_t texture = 0;         // bStringHash des Symbols
    uint8_t bgr[3] = {};          // Farbbytes 0x7313xx (B, G, R)
};

class TrackMapView {
public:
    // Platzhalter "track_map_placeholder": Mitte (Schirm 0..640 x 0..480) und Halbe (Size * 0.5).
    TrackMapView(const TrackMapBounds& bounds, int mode, float center_x, float center_y, float half_w, float half_h);

    // The track line of the drag (option): no map, the cars stand beside the upright line at x by their progress, with
    // the start at the bottom of the placeholder. Own rule, the original has the line but nothing on it.
    void set_line(float x) { line_x_ = x; }
    bool is_line() const { return line_x_.has_value(); }

    // Kartendrehung nachführen (HUD_UpdateRadar 0x58efb0, Glättung 0x5919d0 mit t = dt * 0.9 (0x6b5ac8)).
    void update(const HudState& state, float dt_seconds);

    std::vector<MapVertex> map_polygon(const HudState& state) const;  // 0x58f090
    void map_polygon(const HudState& state, std::vector<MapVertex>& out) const;
    std::vector<MapIcon> icons(const HudState& state) const;  // 0x58f640 je Symbol
    void icons(const HudState& state, std::vector<MapIcon>& out) const;
    const MapModeRow& row() const { return *row_; }
    uint16_t radar_angle() const { return radar_; }

    float clip_x0() const { return cx_ - hx_; }
    float clip_y0() const { return cy_ - hy_; }
    float clip_x1() const { return cx_ + hx_; }
    float clip_y1() const { return cy_ + hy_; }

private:
    void player_uv(const HudState& s, float& u, float& v) const;
    // Projektion 0x590dd0: Punkt in der Kartenebene (Schirmpixel relativ zur Mitte) -> Schirm + q + Alpha.
    MapVertex project(float px, float py) const;
    // Texturkoordinaten der vier Ecken (0x590b50), Reihenfolge oben links, oben rechts, unten rechts, unten links.
    void corner_uvs(float pu, float pv, float uv[4][2]) const;

    std::vector<MapIcon> line_icons(const HudState& state, float line_x) const;

    TrackMapBounds bounds_;
    std::optional<float> line_x_;
    const MapModeRow* row_;
    float cx_, cy_, hx_, hy_;
    uint16_t radar_ = 0x8000;
    float dir_[2] = {1, 0}, dir_vel_[2] = {0, 0};
    bool dir_valid_ = false;
};

// Zeichnet Karte und Symbole (Hud::RenderPass 0x409cd0 ruft TrackMap::Draw nach den FEng-Paketen).
class TrackMapRenderer {
public:
    explicit TrackMapRenderer(GfxDevice* device);
    ~TrackMapRenderer();
    TrackMapRenderer(const TrackMapRenderer&) = delete;
    TrackMapRenderer& operator=(const TrackMapRenderer&) = delete;
    TrackMapRenderer(TrackMapRenderer&&) = delete;
    TrackMapRenderer& operator=(TrackMapRenderer&&) = delete;
    void draw(const TrackMapView& view, const HudState& state, const TextureCache& textures, uint32_t map_texture,
              const ScreenRect& screen);

private:
    GfxDevice* device_;
    struct MapState;
    std::unique_ptr<MapState> map_state_;
};

}  // namespace nfsu::hud
