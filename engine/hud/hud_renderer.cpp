#include "hud/hud_renderer.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "gfx/texture_cache.h"

namespace nfsu::hud {
namespace {

using frontend::FengObject;
using frontend::Font;
using frontend::ObjectData;
using frontend::ObjectType;
using frontend::Resource;
namespace off = frontend::data_offset;

struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};
constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr float kScreenW = 640, kScreenH = 480;

struct Quad {
    IDirect3DTexture9* texture;
    Vertex v[4];
};

struct DrawItem {
    float depth;
    int order;
    std::vector<Quad> quads;
};

// Farbe B, G, R, A (0..255) -> D3DCOLOR (wie frontend/feng_renderer.cpp).
D3DCOLOR to_d3d(const float c[4]) {
    auto ch = [](float v) { return DWORD(std::lround(std::min(255.0f, std::max(0.0f, v)))); };
    return D3DCOLOR_ARGB(ch(c[3]), ch(c[2]), ch(c[1]), ch(c[0]));
}

class Mapper {
public:
    // screen: Lage des virtuellen Schirms im Bildpuffer (gfx/viewport.h ui_rect, ein Faktor für beide Achsen).
    Mapper(const WorldTransform& w, const ScreenRect& area)
        : w_(w), ox_(area.x), oy_(area.y), sx_(area.w / kScreenW), sy_(area.h / kScreenH) {}
    void put(Vertex& v, float ox, float oy, D3DCOLOR color, float u, float t) const {
        const float x = w_.origin_x + w_.axis_x[0] * ox + w_.axis_y[0] * oy;
        const float y = w_.origin_y + w_.axis_x[1] * ox + w_.axis_y[1] * oy;
        v.x = ox_ + (x + kScreenW * 0.5f) * sx_ - 0.5f;
        v.y = oy_ + (y + kScreenH * 0.5f) * sy_ - 0.5f;
        v.z = 0;
        v.rhw = 1;
        v.color = color;
        v.u = u;
        v.v = t;
    }

private:
    WorldTransform w_;
    float ox_, oy_, sx_, sy_;
};

// Sichtbarkeit je Objekt, nicht über die Elternkette: HudManager 0x4a8e40 macht zuerst alle Objekte des
// Pakets unsichtbar (0x4f6a10 besucht rekursiv auch Gruppen wie GaugeCluster), die Widgets zeigen danach
// nur ihre eigenen Objekte. Würde eine unsichtbare Gruppe ihre Kinder verbergen, bliebe der Tacho im Spiel
// unsichtbar. HudWidget::SetVisible 0x49fec0 zeigt bei Gruppen zusätzlich die Kinder (abgeleitet, vermutet).
bool chain_visible(const HudScreen& s, int object) { return s.player().state(object).visible; }

void image_quads(const HudScreen& s, int i, const WorldTransform& w, const frontend::FengAssets& a,
                 const ScreenRect& area, std::vector<Quad>& out) {
    const FengObject& o = s.package().objects[i];
    const ObjectData d = s.data(i);
    IDirect3DTexture9* const fallback = a.textures->find(0);
    IDirect3DTexture9* tex = fallback;
    // Bild ohne Ressource (track_map_placeholder): nur Platzhalter, keine Textur, nicht gezeichnet (vermutet).
    if (o.resource < 0 && !s.player().state(i).texture_hash) return;
    if (o.resource >= 0 && size_t(o.resource) < s.package().resources.size()) {
        const Resource& r = s.package().resources[o.resource];
        if (r.kind == Resource::Texture) tex = a.textures->find(r.name_hash);
    }
    if (const uint32_t h = s.player().state(i).texture_hash) {
        IDirect3DTexture9* code_tex = a.textures->find(h);
        if (code_tex != fallback) tex = code_tex;
    }
    const float hx = d.f(off::Size) * 0.5f, hy = d.f(off::Size + 1) * 0.5f;  // 0x4f6d10, 0x6cc7dc
    const float u0 = d.f(off::UpperLeft), v0 = d.f(off::UpperLeft + 1);
    const float u1 = d.f(off::LowerRight), v1 = d.f(off::LowerRight + 1);
    D3DCOLOR col[4];
    if (o.type == ObjectType::ColoredImage && o.data_dwords >= off::CornerColors + 16) {
        for (int k = 0; k < 4; ++k) {
            float c[4];
            for (int ch = 0; ch < 4; ++ch)
                c[ch] = w.color[ch] * std::min(255.0f, std::max(0.0f, float(d.i(off::CornerColors + 4 * k + ch)))) / 255.0f;
            col[k] = to_d3d(c);
        }
    } else {
        for (D3DCOLOR& c : col) c = to_d3d(w.color);
    }
    const Mapper m(w, area);
    Quad q;
    q.texture = tex;
    m.put(q.v[0], -hx, -hy, col[0], u0, v0);
    m.put(q.v[1], hx, -hy, col[1], u1, v0);
    m.put(q.v[2], hx, hy, col[2], u1, v1);
    m.put(q.v[3], -hx, hy, col[3], u0, v1);
    out.push_back(q);
}

// Zeilen wie in frontend/feng_renderer.cpp: '^' und '\n' brechen um (FUN_004f48b0), "$$" ist '$'.
std::vector<std::u16string> split_lines(const std::u16string& text) {
    std::vector<std::u16string> lines(1);
    bool double_dollar = false;
    for (size_t i = 0; i < text.size(); ++i) {
        char16_t c = text[i];
        if (c == u'\n' || c == u'^') {
            lines.emplace_back();
            continue;
        }
        if (c == u'\r') continue;
        if (c == u'$') {
            if (i + 1 < text.size() && text[i + 1] == u'$') {
                ++i;
                double_dollar = true;
            } else if (!double_dollar) {
                break;
            }
        }
        lines.back().push_back(c);
    }
    return lines;
}

void string_quads(const HudScreen& s, int i, const WorldTransform& w, const frontend::FengAssets& a,
                 const ScreenRect& area, std::vector<Quad>& out) {
    const FengObject& o = s.package().objects[i];
    if (o.resource < 0 || size_t(o.resource) >= s.package().resources.size() || !a.fonts) return;
    const Font* font = frontend::find_font(*a.fonts, s.package().resources[o.resource].name_hash);
    if (!font) return;
    IDirect3DTexture9* tex = a.textures->find(font->texture_hash);
    D3DSURFACE_DESC desc;
    if (FAILED(tex->GetLevelDesc(0, &desc)) || desc.Width == 0 || desc.Height == 0) return;
    const float tw = float(desc.Width), th = float(desc.Height);
    const ObjectData d = s.data(i);
    const std::vector<std::u16string> lines =
        split_lines(frontend::object_text(o, s.player().state(i), a.language));
    const float step = font->line_height + float(o.leading);
    const float total = float(lines.size()) * font->line_height + float(lines.size() - 1) * float(o.leading);
    float y = (o.justification & 4) ? -0.5f * total : (o.justification & 8) ? -total : 0.0f;
    const float sx = d.f(off::Size), sy = d.f(off::Size + 1);
    const D3DCOLOR color = to_d3d(w.color);
    const Mapper m(w, area);
    for (const std::u16string& line : lines) {
        const float lw = font->line_width(line);
        float x = (o.justification & 1) ? -0.5f * lw : (o.justification & 2) ? -lw : 0.0f;
        for (char16_t c : line) {
            const frontend::Glyph* g = font->find(c);
            if (!g) continue;
            if (g->width > 0 && g->height > 0) {
                // FUN_004f4790: Breite mindestens 4 (0x6cc908), UV mit einem Texel Rand.
                const float x0 = x + g->x_offset, y0 = y + g->y_offset;
                const float x1 = x0 + std::max(float(g->width), 4.0f), y1 = y0 + g->height;
                // Abweichung: einen halben Texel weniger Rand als 0x4f4790. Der Atlas legt die nächste Glyphe schon
                // zwei Texel neben die Zelle; mit dem vollen Rand griff der bilineare Filter beim Vergrößern einen
                // halben Texel darüber hinaus und zog Stücke des Nachbarn als helle Linien an den Zellrand. Mit
                // u - 0,5 .. u + Breite + 0,5 treffen alle Abgriffe nur die Glyphe und ihren leeren Rand (Alpha 0).
                const float u0 = (float(g->u) - 0.5f) / tw, v0 = (float(g->v) - 0.5f) / th;
                const float u1 = (float(g->u) + g->width + 0.5f) / tw, v1 = (float(g->v) + g->height + 0.5f) / th;
                Quad q;
                q.texture = tex;
                m.put(q.v[0], x0 * sx, y0 * sy, color, u0, v0);
                m.put(q.v[1], x1 * sx, y0 * sy, color, u1, v0);
                m.put(q.v[2], x1 * sx, y1 * sy, color, u1, v1);
                m.put(q.v[3], x0 * sx, y1 * sy, color, u0, v1);
                out.push_back(q);
            }
            x += g->advance;
        }
        y += step;
    }
}

}  // namespace

void HudRenderer::draw(const HudScreen& screen, const frontend::FengAssets& assets, const ScreenRect& area) {
    if (!assets.textures) return;
    std::vector<DrawItem> items;
    for (size_t i = 0; i < screen.object_count(); ++i) {
        const FengObject& o = screen.package().objects[i];
        if (o.type != ObjectType::Image && o.type != ObjectType::ColoredImage && o.type != ObjectType::String) continue;
        if (!chain_visible(screen, int(i))) continue;
        const WorldTransform w = screen.world(int(i));
        if (w.color[3] <= 0.5f) continue;  // 0x4f5d80 übergeht Objekte mit Alpha 0
        DrawItem item{w.depth, int(i), {}};
        if (o.type == ObjectType::String) string_quads(screen, int(i), w, assets, area, item.quads);
        else image_quads(screen, int(i), w, assets, area, item.quads);
        if (!item.quads.empty()) items.push_back(std::move(item));
    }
    std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) {
        return a.depth != b.depth ? a.depth > b.depth : a.order > b.order;
    });

    IDirect3DDevice9* d = device_;
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    d->SetRenderState(D3DRS_LIGHTING, FALSE);
    d->SetRenderState(D3DRS_FOGENABLE, FALSE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    d->SetVertexShader(nullptr);
    d->SetPixelShader(nullptr);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d->SetFVF(kFvf);
    for (const DrawItem& item : items)
        for (const Quad& q : item.quads) {
            d->SetTexture(0, q.texture);
            d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, q.v, sizeof(Vertex));
        }
    d->SetTexture(0, nullptr);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}

}  // namespace nfsu::hud
