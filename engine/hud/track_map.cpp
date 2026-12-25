#include "hud/track_map.h"

#include <algorithm>
#include <cmath>

#include "core/hash.h"
#include "gfx/color.h"
#include "gfx/texture_cache.h"
#if !NFSU_D3D9
#include "gfx/native_render.h"
#include "gfx/native_sprite.h"
#endif
#include "hud/hud_formulas.h"

namespace nfsu::hud {
namespace {

constexpr float kPi = 3.14159265358979f;

// Werte aus TrackMap::InitModeTable 0x5912b0 (Immediates, Floats aus den Bitmustern).
// tilt, focal, ox, oy, add_x, add_y, view_x, view_y, zoom, icon, start_w, start_h, rotate, follow, rotate_icons,
// alpha, draw, frame
const MapModeRow kRows[12] = {
    {0xffff, 200, 0, 0, 150, 0, 1, 1, false, 0.07f, 0.045f, 0.15f, false, false, false, 1.0f, true, false},
    {0xd57a, 200, 0, -20, 37, 75, 0.564f, 0.2837f, false, 0.0959f, 0.025f, 0.135f, true, true, true, 0.2f, true, false},
    {0xd5da, 200, 0, -12, 25.5f, 49.3568f, 0.4418f, 0.2021f, false, 0.0959f, 0.035f, 0.17f, false, true, true, 0.2f,
     true, false},
    {0xffff, 200, 0, 0, 30, 30, 0.33f, 0.33f, false, 0.1f, 0.04f, 0.185f, true, true, true, 0.2f, true, false},
    {0xffff, 200, 0, 0, 15, 15, 0.33f, 0.33f, false, 0.1f, 0.04f, 0.195f, false, true, true, 0.2f, true, false},
    {0xffff, 200, 0, 0, 0, 0, 1, 1, false, 0.06f, 0.03f, 0.095f, false, false, true, 0.29f, true, false},
    {0, 0, 0, 0, 0, 0, 0, 0, false, 0, 0, 0, false, false, false, 0, false, false},
    {0xffff, 200, 0, 0, 0, 0, 1, 1, false, 0.07f, 0.045f, 0.15f, false, false, false, 0.2f, true, false},
    {0xffff, 200, 0, 0, 0, 0, 1, 1, false, 0.07f, 0.045f, 0.15f, false, false, false, 0.2f, true, false},
    {0xffff, 200, 0, 0, 0, 0, 1, 1, false, 0.06f, 0.03f, 0.095f, false, false, true, 0.29f, true, false},
    {0xffff, 200, 0, 0, 30, 30, 0.33f, 0.33f, true, 0.1f, 0.04f, 0.185f, true, true, true, 0.2f, true, false},
    {0xffff, 200, 0, 0, 100, 0, 0, 0, false, 0.06f, 0.04f, 0.185f, false, false, true, 1.0f, true, false},
};

// Farbbytes B, G, R aus 0x5912b0 (0x7313xx), Alpha bleibt 0x80 aus ePoly::ePoly 0x40be70.
const uint8_t kFollowedColor[3] = {0x00, 0x40, 0x7a};  // 0x7313e9
const uint8_t kHumanColor[3] = {0x00, 0x42, 0xff};     // 0x7313dd
const uint8_t kOpponentColor[3] = {0x00, 0x00, 0x80};  // 0x7313e0
const uint8_t kStartColor[3] = {0x84, 0xa9, 0xeb};     // 0x7313e6

uint16_t angle16_from_radians(float r) {
    return uint16_t(ftol(double(r) * 65536.0 / (2.0 * kPi)) & 0xffff);
}

}  // namespace

const MapModeRow& map_mode_row(int mode) {
    return kRows[std::min(11, std::max(0, mode))];
}

int select_map_mode(int saved_mode, bool flag_701084) {
    int mode = saved_mode;
    if (mode == 1 && !flag_701084) mode = 3;
    static const int kAllowed[5] = {1, 3, 11, 5, 6};  // 0x6f03d4
    for (int m : kAllowed)
        if (m == mode) return mode;
    return kAllowed[0];
}

bool load_track_map_bounds(const ChunkFile& globalb, int track_id, TrackMapBounds& out) {
    bool found = false;
    globalb.walk([&](const Chunk& c, int) {
        if (c.id != 0x34201 || found) return;
        for (size_t o = 0; o + 0xfc <= c.payload.size; o += 0xfc) {
            if (c.payload.read<int16_t>(o + 0x6c) != track_id) continue;
            out.x0 = c.payload.read<float>(o + 0x8c);
            out.y0 = c.payload.read<float>(o + 0x90);
            out.size = c.payload.read<float>(o + 0x94);
            out.rotation = c.payload.read<uint16_t>(o + 0x98);
            out.start_angle = c.payload.read<uint16_t>(o + 0x9a);
            out.finish_angle = c.payload.read<uint16_t>(o + 0x9c);
            found = out.size != 0;
            return;
        }
    });
    return found;
}

std::vector<MapVertex> clip_to_rect(const std::vector<MapVertex>& poly, float x0, float y0, float x1, float y1) {
    auto lerp = [](const MapVertex& a, const MapVertex& b, float t) {
        MapVertex r;
        r.x = a.x + (b.x - a.x) * t;
        r.y = a.y + (b.y - a.y) * t;
        r.uq = a.uq + (b.uq - a.uq) * t;
        r.vq = a.vq + (b.vq - a.vq) * t;
        r.q = a.q + (b.q - a.q) * t;
        r.alpha = float(ftol(a.alpha + (b.alpha - a.alpha) * t));  // 0x58fe82: Alpha per ftol
        return r;
    };
    // Abstand zur Kante, >= 0 heißt innen (0x58fc7a ff. vergleichen gegen 0).
    auto clip = [&](const std::vector<MapVertex>& in, auto dist) {
        std::vector<MapVertex> out;
        for (size_t i = 0; i < in.size(); ++i) {
            const MapVertex& a = in[i];
            const MapVertex& b = in[(i + 1) % in.size()];
            const float da = dist(a), db = dist(b);
            if (da >= 0) out.push_back(a);
            if ((da >= 0) != (db >= 0)) out.push_back(lerp(a, b, da / (da - db)));
        }
        return out;
    };
    std::vector<MapVertex> p = poly;
    p = clip(p, [&](const MapVertex& v) { return v.x - x0; });
    p = clip(p, [&](const MapVertex& v) { return x1 - v.x; });
    p = clip(p, [&](const MapVertex& v) { return v.y - y0; });
    p = clip(p, [&](const MapVertex& v) { return y1 - v.y; });
    return p.size() >= 3 ? p : std::vector<MapVertex>{};
}

TrackMapView::TrackMapView(const TrackMapBounds& bounds, int mode, float center_x, float center_y, float half_w,
                           float half_h)
    : bounds_(bounds), row_(&map_mode_row(mode)), cx_(center_x), cy_(center_y), hx_(half_w), hy_(half_h) {}

void TrackMapView::update(const HudState& state, float dt_seconds) {
    if (!row_->rotate) {
        radar_ = 0x8000;  // HUD_UpdateRadar: -0x8000
        return;
    }
    // Ziel: Blickrichtung der Kamera in Kartenkoordinaten (v nach unten, also y gespiegelt).
    const float tx = std::cos(state.camera_heading), ty = -std::sin(state.camera_heading);
    if (!dir_valid_) {
        dir_[0] = tx;
        dir_[1] = ty;
        dir_valid_ = true;
    } else {
        const float t = dt_seconds * 0.9f;  // (Uhr - map+0x10) * 0x6b5ac8 * 0x6cca38
        hermite_follow(dir_[0], dir_vel_[0], tx, t);
        hermite_follow(dir_[1], dir_vel_[1], ty, t);
    }
    // Ausrichtung so, dass die Blickrichtung oben liegt: Ecke "vorn" (lokal y > 0) bekommt die Richtung
    // (-s, c) mit dem Drehwinkel radar; daraus radar = atan2(-d.u, d.v). Das Original rechnet
    // Atan2ToAngle16 - 0x8000 auf dem Kamerablick (0x58efb0); die Achsenwahl dort ist nicht gelesen (vermutet).
    radar_ = angle16_from_radians(std::atan2(-dir_[0], dir_[1]));
}

void TrackMapView::player_uv(const HudState& s, float& u, float& v) const {
    u = v = 0.5f;
    for (const HudMapCar& c : s.cars)
        if (c.followed) world_to_map(bounds_, c.x, c.y, u, v);
}

void TrackMapView::corner_uvs(float pu, float pv, float uv[4][2]) const {
    if (!row_->follow) {
        // 0x58f090: ganze Karte 0,0 / 1,0 / 1,1 / 0,1
        const float full[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i = 0; i < 4; ++i) uv[i][0] = full[i][0], uv[i][1] = full[i][1];
        return;
    }
    // 0x590b50 mit a = +0x18, b = +0x1c, c = d = (a + b) * 0.5: lokale Ecken (c, a), (-c, a), (-c, -b), (c, -b),
    // gedreht mit Matrix_RotationZ_Angle16 0x40b930 (Zeilenvektor: x' = x c - y s, y' = x s + y c), plus Spielerort.
    const float a = row_->view_x, b = row_->view_y, c = (a + b) * 0.5f;  // 0x6cc7dc
    const float local[4][2] = {{c, a}, {-c, a}, {-c, -b}, {c, -b}};
    const float cs = angle16_cos(radar_), sn = angle16_sin(radar_);
    for (int i = 0; i < 4; ++i) {
        uv[i][0] = local[i][0] * cs - local[i][1] * sn + pu;
        uv[i][1] = local[i][0] * sn + local[i][1] * cs + pv;
    }
}

MapVertex TrackMapView::project(float px, float py) const {
    // 0x590dd0: Drehung um x (0x40b990, y' = y c, z = y s), dann x * f / (f + z) + Mitte.
    const float c = angle16_cos(row_->tilt), s = angle16_sin(row_->tilt);
    const float y = py * c, z = py * s;
    const float f = row_->focal;
    MapVertex v;
    v.x = f * px / (f + z) + cx_ + row_->offset_x;
    v.y = f * y / (f + z) + cy_ + row_->offset_y;
    v.q = 1.0f / (f + z);  // 0x58f517 ff.: Texturkoordinaten mal 1 / (f + z)
    // Eckalpha: z > 0: (1 - z / ((add_y + Halbe) * 2/3)) * 128 als Byte (0x6ccc98, 0x6cc7c4), sonst 0x80.
    int alpha = 0x80;
    if (z > 0) alpha = ftol((1.0f - z / ((row_->add_y + hy_) * 0.6666667f)) * 128.0f) & 0xff;
    v.alpha = float(alpha);
    return v;
}

std::vector<MapVertex> TrackMapView::map_polygon(const HudState& state) const {
    std::vector<MapVertex> out;
    map_polygon(state, out);
    return out;
}

void TrackMapView::map_polygon(const HudState& state, std::vector<MapVertex>& out) const {
    out.clear();
    if (!row_->draw) return;
    float pu, pv;
    player_uv(state, pu, pv);
    float uv[4][2];
    corner_uvs(pu, pv, uv);
    const float hx = row_->add_x + hx_, hy = row_->add_y + hy_;
    const float corners[4][2] = {{-hx, -hy}, {hx, -hy}, {hx, hy}, {-hx, hy}};
    std::vector<MapVertex> poly;
    for (int i = 0; i < 4; ++i) {
        MapVertex v = project(corners[i][0], corners[i][1]);
        v.uq = uv[i][0] * v.q;
        v.vq = uv[i][1] * v.q;
        v.alpha = float(ftol(v.alpha * row_->alpha));  // 0x58f4a2: Byte mal Zeile +0x34
        poly.push_back(v);
    }
    out = clip_to_rect(poly, clip_x0(), clip_y0(), clip_x1(), clip_y1());
}

std::vector<MapIcon> TrackMapView::icons(const HudState& state) const {
    std::vector<MapIcon> out;
    icons(state, out);
    return out;
}

void TrackMapView::icons(const HudState& state, std::vector<MapIcon>& out) const {
    size_t used = 0;
    if (!row_->draw) {
        out.clear();
        return;
    }
    float pu, pv;
    player_uv(state, pu, pv);
    float uv[4][2];
    corner_uvs(pu, pv, uv);
    const float hx = row_->add_x + hx_, hy = row_->add_y + hy_;
    // Kartenpunkt -> Punkt der Kartenebene vor der Kippung. Die Karte bildet das Viereck uv[] affin auf
    // die Ecken (-hx,-hy) .. (hx,hy) ab; Symbole sitzen dort, wo ihr Ort auf dem Kartenbild liegt.
    // (Das Original rechnet in 0x58f640 über -(Ecke * 2 * Halbe) mit einer nicht gelesenen Matrix; vermutet.)
    const float ex[2] = {uv[1][0] - uv[0][0], uv[1][1] - uv[0][1]};
    const float ey[2] = {uv[3][0] - uv[0][0], uv[3][1] - uv[0][1]};
    const float det = ex[0] * ey[1] - ex[1] * ey[0];
    auto plane = [&](float u, float v, float& x, float& y, bool& inside) {
        const float du = u - uv[0][0], dv = v - uv[0][1];
        const float s = (du * ey[1] - dv * ey[0]) / det, t = (ex[0] * dv - ex[1] * du) / det;
        inside = s >= 0 && s <= 1 && t >= 0 && t <= 1;  // PointInPolygon2D über die vier Kartenecken
        x = -hx + 2 * hx * s;
        y = -hy + 2 * hy * t;
    };
    auto add = [&](float wx, float wy, float heading, float half_w, float half_h, uint32_t tex, const uint8_t* bgr) {
        float u, v, x, y;
        bool inside;
        world_to_map(bounds_, wx, wy, u, v);
        plane(u, v, x, y, inside);
        if (!inside) return;
        // Richtung auf der Kartenebene: Punkt 10 m voraus abbilden.
        float u2, v2, x2, y2;
        bool in2;
        world_to_map(bounds_, wx + 10 * std::cos(heading), wy + 10 * std::sin(heading), u2, v2);
        plane(u2, v2, x2, y2, in2);
        float fx = x2 - x, fy = y2 - y;
        const float len = std::sqrt(fx * fx + fy * fy);
        if (len > 0)
            fx /= len, fy /= len;
        else
            fx = 0, fy = -1;
        // CAR_MARKERB hat die Spitze unten im Bild; 0x58f640 legt die Ecken als -(Ecke * 2 * Halbe), also um
        // 180 Grad gedreht. Hier: Texturunterkante in Fahrtrichtung, rechts = (-fy, fx).
        const float rx = -fy, ry = fx;
        const float corner[4][2] = {{1, -1}, {-1, -1}, {-1, 1}, {1, 1}};  // Ecken zu UV oben links .. unten links
        const float tuv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        if (used == out.size()) out.emplace_back();
        MapIcon& icon = out[used];
        icon.texture = tex;
        for (int k = 0; k < 3; ++k) icon.bgr[k] = bgr[k];
        std::vector<MapVertex> poly;
        for (int i = 0; i < 4; ++i) {
            const float px = x + rx * corner[i][0] * half_w + fx * corner[i][1] * half_h;
            const float py = y + ry * corner[i][0] * half_w + fy * corner[i][1] * half_h;
            MapVertex mv = project(px, py);
            mv.uq = tuv[i][0] * mv.q;
            mv.vq = tuv[i][1] * mv.q;
            mv.alpha = 0x80;  // ePoly-Vorgabe, Symbole bekommen den Faktor +0x34 nicht
            poly.push_back(mv);
        }
        icon.poly = clip_to_rect(poly, clip_x0(), clip_y0(), clip_x1(), clip_y1());
        if (!icon.poly.empty()) ++used;
    };
    // Halbe Symbolgröße: Größe * 0.5 * 2 * (Zugabe + Halbe) (0x58f640: fVar1 = 2 * (+0x10 + map+0x70)).
    if (state.has_start_line && row_->rotate_icons) {
        // Startlinie quer zur Fahrtrichtung: +0x28 quer (x), +0x2c längs (y) in 0x58f640; hier quer gelegt.
        add(state.start_x, state.start_y, state.start_heading, row_->start_h * hy, row_->start_w * hx,
            string_hash("START_LINE"), kStartColor);
        // Sprint: dasselbe Symbol ein zweites Mal an der Ziellinie (0x58e810 bei [0x78a318]).
        if (state.has_finish_line)
            add(state.finish_x, state.finish_y, state.finish_heading, row_->start_h * hy, row_->start_w * hx,
                string_hash("START_LINE"), kStartColor);
    }
    const uint32_t marker = string_hash(row_->rotate_icons ? "CAR_MARKERB" : "CAR_MARKER");
    // Reihenfolge wie 0x58e810: erst Menschen (Schleife über [0x7361f8+0x1c..+0x20)), dann KI.
    for (int pass = 0; pass < 2; ++pass)
        for (const HudMapCar& c : state.cars) {
            if (c.human != (pass == 0)) continue;
            const uint8_t* col = c.followed ? kFollowedColor : (c.human ? kHumanColor : kOpponentColor);
            add(c.x, c.y, c.heading, row_->icon_size * hx, row_->icon_size * hy, marker, col);
        }
    out.resize(used);
}

#if NFSU_D3D9
void TrackMapRenderer::draw(const TrackMapView& view, const HudState& state, const TextureCache& textures,
                            uint32_t map_texture, const ScreenRect& screen) {
    struct Vertex {
        float x, y, z, rhw;
        D3DCOLOR color;
        float u, v;
    };
    const float sx = screen.w / 640.0f, sy = screen.h / 480.0f;
    auto emit = [&](const std::vector<MapVertex>& poly, const uint8_t bgr[3], IDirect3DTexture9* tex) {
        if (poly.size() < 3) return;
        std::vector<Vertex> v(poly.size());
        for (size_t i = 0; i < poly.size(); ++i) {
            const MapVertex& p = poly[i];
            v[i].x = screen.x + p.x * sx - 0.5f;
            v[i].y = screen.y + p.y * sy - 0.5f;
            v[i].z = 0;
            v[i].rhw = p.q;  // perspektivisch richtige Interpolation von u, v (projektive Koordinaten in 0x58f090)
            v[i].color = D3DCOLOR_ARGB(uint8_t(p.alpha), bgr[2], bgr[1], bgr[0]);
            v[i].u = p.uq / p.q;
            v[i].v = p.vq / p.q;
        }
        device_->SetTexture(0, tex);
        device_->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, UINT(v.size() - 2), v.data(), sizeof(Vertex));
    };
    IDirect3DDevice9* d = device_;
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    d->SetRenderState(D3DRS_LIGHTING, FALSE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    d->SetVertexShader(nullptr);
    d->SetPixelShader(nullptr);
    // ePoly-Farbe 0x80 gilt als 1.0 (Vorgabe 0x80808080 in 0x40be70): MODULATE2X (vermutet, die Zustände
    // aus 0x40f3d0 / 0x410550 sind nicht gelesen).
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE2X);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    const uint8_t grey[3] = {0x80, 0x80, 0x80};
    emit(view.map_polygon(state), grey, textures.find(map_texture));
    for (const MapIcon& icon : view.icons(state)) emit(icon.poly, icon.bgr, textures.find(icon.texture));
    d->SetTexture(0, nullptr);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}
#else
struct TrackMapRenderer::NativeState {
    std::unique_ptr<gfx::SpriteRenderer> sprite;
    std::vector<gfx::SpriteVertex> vertices;
    std::vector<gfx::SpriteVertex> icon_vertices;
    std::vector<MapVertex> map_polygon;
    std::vector<MapIcon> icons;
};

TrackMapRenderer::TrackMapRenderer(GfxDevice* device) : device_(device) {}
TrackMapRenderer::~TrackMapRenderer() = default;

void TrackMapRenderer::draw(const TrackMapView& view, const HudState& state, const TextureCache& textures,
                            uint32_t map_texture, const ScreenRect& screen) {
    if (!native_) {
        native_ = std::make_unique<NativeState>();
        native_->sprite = std::make_unique<gfx::SpriteRenderer>(*device_, true, gfx::SpriteMode::Modulate2x);
    }
    const float sx = screen.w / 640.0f, sy = screen.h / 480.0f;
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Point);
    const render::StateSnapshot saved = device_->save_state();
    auto make_vertex = [&](const MapVertex& p, const uint8_t bgr[3]) {
        gfx::SpriteVertex v;
        v.x = screen.x + p.x * sx - 0.5f;
        v.y = screen.y + p.y * sy - 0.5f;
        v.z = 0;
        v.rhw = p.q;
        v.color = color_argb(uint8_t(p.alpha), bgr[2], bgr[1], bgr[0]);
        v.u = p.uq / p.q;
        v.v = p.vq / p.q;
        return v;
    };
    auto emit = [&](const std::vector<MapVertex>& poly, const uint8_t bgr[3], GfxTexture* tex) {
        if (poly.size() < 3) return;
        std::vector<gfx::SpriteVertex>& v = native_->vertices;
        v.resize(poly.size());
        for (size_t i = 0; i < poly.size(); ++i) v[i] = make_vertex(poly[i], bgr);
        native_->sprite->draw(tex, sampler, v.data(), uint32_t(v.size()), render::PrimitiveTopology::TriangleFan);
    };
    const uint8_t grey[3] = {0x80, 0x80, 0x80};
    view.map_polygon(state, native_->map_polygon);
    emit(native_->map_polygon, grey, textures.find(map_texture));
    view.icons(state, native_->icons);
    GfxTexture* batch_texture = nullptr;
    auto flush_icons = [&]() {
        if (native_->icon_vertices.empty()) return;
        native_->sprite->draw(batch_texture, sampler, native_->icon_vertices.data(),
                              uint32_t(native_->icon_vertices.size()), render::PrimitiveTopology::TriangleList);
        native_->icon_vertices.clear();
    };
    for (const MapIcon& icon : native_->icons) {
        if (icon.poly.size() < 3) continue;
        GfxTexture* tex = textures.find(icon.texture);
        if (tex != batch_texture) {
            flush_icons();
            batch_texture = tex;
        }
        for (size_t i = 1; i + 1 < icon.poly.size(); ++i) {
            native_->icon_vertices.push_back(make_vertex(icon.poly[0], icon.bgr));
            native_->icon_vertices.push_back(make_vertex(icon.poly[i], icon.bgr));
            native_->icon_vertices.push_back(make_vertex(icon.poly[i + 1], icon.bgr));
        }
    }
    flush_icons();
    device_->restore_state(saved);
}
#endif

}  // namespace nfsu::hud
