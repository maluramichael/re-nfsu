#include "hud/hud_renderer.h"
#if NFSU_D3D9
#include "gfx/screen_states.h"
#endif

#include <algorithm>
#include <cmath>
#include <vector>

#include "gfx/color.h"
#include "gfx/texture_cache.h"

namespace nfsu::hud {
namespace {

using frontend::FengObject;
using frontend::Font;
using frontend::ObjectData;
using frontend::ObjectType;
using frontend::Resource;
namespace off = frontend::data_offset;
using detail::CachedGlyph;
using detail::Quad;
using detail::StringLayout;
using detail::Vertex;

constexpr float kScreenW = 640, kScreenH = 480;

// Farbe B, G, R, A (0..255) -> D3DCOLOR (wie frontend/feng_renderer.cpp).
Color to_d3d(const float c[4]) {
    auto ch = [](float v) { return uint32_t(std::lround(std::min(255.0f, std::max(0.0f, v)))); };
    return color_argb(ch(c[3]), ch(c[2]), ch(c[1]), ch(c[0]));
}

class Mapper {
public:
    // screen: Lage des virtuellen Schirms im Bildpuffer (gfx/viewport.h ui_rect, ein Faktor für beide Achsen).
    Mapper(const WorldTransform& w, const ScreenRect& area)
        : w_(w), ox_(area.x), oy_(area.y), sx_(area.w / kScreenW), sy_(area.h / kScreenH) {}
    void put(Vertex& v, float ox, float oy, Color color, float u, float t) const {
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
bool chain_visible(const HudScreen& s, int object) {
    return s.player().state(object).visible;
}

void image_quads(const HudScreen& s, int i, const WorldTransform& w, const frontend::FengAssets& a,
                 const ScreenRect& area, float depth, int order, int& sequence, std::vector<Quad>& out) {
    const FengObject& o = s.package().objects[i];
    const ObjectData d = s.data(i);
    GfxTexture* const fallback = a.textures->find(0);
    GfxTexture* tex = fallback;
    // Bild ohne Ressource (track_map_placeholder): nur Platzhalter, keine Textur, nicht gezeichnet (vermutet).
    if (o.resource < 0 && !s.player().state(i).texture_hash) return;
    if (o.resource >= 0 && size_t(o.resource) < s.package().resources.size()) {
        const Resource& r = s.package().resources[o.resource];
        if (r.kind == Resource::Texture) tex = a.textures->find(r.name_hash);
    }
    if (const uint32_t h = s.player().state(i).texture_hash) {
        GfxTexture* code_tex = a.textures->find(h);
        if (code_tex != fallback) tex = code_tex;
    }
    const float hx = d.f(off::Size) * 0.5f, hy = d.f(off::Size + 1) * 0.5f;  // 0x4f6d10, 0x6cc7dc
    const float u0 = d.f(off::UpperLeft), v0 = d.f(off::UpperLeft + 1);
    const float u1 = d.f(off::LowerRight), v1 = d.f(off::LowerRight + 1);
    Color col[4];
    if (o.type == ObjectType::ColoredImage && o.data_dwords >= off::CornerColors + 16) {
        for (int k = 0; k < 4; ++k) {
            float c[4];
            for (int ch = 0; ch < 4; ++ch)
                c[ch] =
                    w.color[ch] * std::min(255.0f, std::max(0.0f, float(d.i(off::CornerColors + 4 * k + ch)))) / 255.0f;
            col[k] = to_d3d(c);
        }
    } else {
        for (Color& c : col) c = to_d3d(w.color);
    }
    const Mapper m(w, area);
    Quad q;
    q.texture = tex;
    q.depth = depth;
    q.order = order;
    q.sequence = sequence++;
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
        const char16_t c = text[i];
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

// The glyph rectangles of cache.text in cache.font, relative to the anchor of the object.
void layout_glyphs(StringLayout& cache) {
    cache.glyphs.clear();
    const frontend::Font* font = cache.font;
    uint32_t tex_w = 0, tex_h = 0;
    texture_size(cache.texture, tex_w, tex_h);
    const float tw = float(tex_w), th = float(tex_h);
    const std::vector<std::u16string> lines = split_lines(cache.text);
    const float leading = float(cache.leading);
    const float step = font->line_height + leading;
    const float total = float(lines.size()) * font->line_height + float(lines.size() - 1) * leading;
    float y = (cache.justification & 4) ? -0.5f * total : (cache.justification & 8) ? -total : 0.0f;
    for (const std::u16string& line : lines) {
        const float lw = font->line_width(line);
        float x = (cache.justification & 1) ? -0.5f * lw : (cache.justification & 2) ? -lw : 0.0f;
        for (char16_t const c : line) {
            const frontend::Glyph* g = font->find(c);
            if (!g) continue;
            if (g->width > 0 && g->height > 0) {
                // FUN_004f4790: Breite mindestens 4 (0x6cc908), UV mit einem Texel Rand.
                const float x0 = x + g->x_offset, y0 = y + g->y_offset;
                const float x1 = x0 + std::max(float(g->width), 4.0f), y1 = y0 + g->height;
                const frontend::GlyphUv uv = frontend::glyph_uv(*g, tw, th);  // halber Texel Rand (frontend/font.h)
                cache.glyphs.push_back(
                    {x0 * cache.sx, y0 * cache.sy, x1 * cache.sx, y1 * cache.sy, uv.u0, uv.v0, uv.u1, uv.v1});
            }
            x += g->advance;
        }
        y += step;
    }
}

void string_quads(const HudScreen& s, int i, const WorldTransform& w, const frontend::FengAssets& a,
                  const ScreenRect& area, float depth, int order, int& sequence, std::vector<Quad>& out,
                  StringLayout& cache) {
    const FengObject& o = s.package().objects[i];
    if (o.resource < 0 || size_t(o.resource) >= s.package().resources.size() || !a.fonts) return;
    const Font* font = frontend::find_font(*a.fonts, s.package().resources[o.resource].name_hash);
    if (!font) return;
    GfxTexture* tex = a.textures->find(font->texture_hash);
    uint32_t tex_w = 0, tex_h = 0;
    texture_size(tex, tex_w, tex_h);
    if (tex_w == 0 || tex_h == 0) return;
    const ObjectData d = s.data(i);
    const float sx = d.f(off::Size), sy = d.f(off::Size + 1);
    const std::u16string text = frontend::object_text(o, s.player().state(i), a.language);
    if (!cache.valid || cache.text != text || cache.font != font || cache.texture != tex || cache.sx != sx ||
        cache.sy != sy || cache.justification != int(o.justification) || cache.leading != int(o.leading)) {
        cache.text = text;
        cache.font = font;
        cache.texture = tex;
        cache.sx = sx;
        cache.sy = sy;
        cache.justification = int(o.justification);
        cache.leading = int(o.leading);
        layout_glyphs(cache);
        cache.valid = true;
    }
    const Color color = to_d3d(w.color);
    const Mapper m(w, area);
    for (const CachedGlyph& g : cache.glyphs) {
        Quad q;
        q.texture = tex;
        q.depth = depth;
        q.order = order;
        q.sequence = sequence++;
        m.put(q.v[0], g.x0, g.y0, color, g.u0, g.v0);
        m.put(q.v[1], g.x1, g.y0, color, g.u1, g.v0);
        m.put(q.v[2], g.x1, g.y1, color, g.u1, g.v1);
        m.put(q.v[3], g.x0, g.y1, color, g.u0, g.v1);
        out.push_back(q);
    }
}
}  // namespace

void HudRenderer::draw(const HudScreen& screen, const frontend::FengAssets& assets, const ScreenRect& area) {
    if (!assets.textures) return;
#if !NFSU_D3D9
    if (!scratch_) scratch_ = std::make_unique<Scratch>();
    std::vector<Quad>& quads = scratch_->quads;
    std::vector<StringLayout>& strings = scratch_->strings;
    strings.resize(screen.object_count());
#else
    std::vector<Quad> quads;
    std::vector<StringLayout> strings(screen.object_count());
#endif
    quads.clear();
    int sequence = 0;
    for (size_t i = 0; i < screen.object_count(); ++i) {
        const FengObject& o = screen.package().objects[i];
        if (o.type != ObjectType::Image && o.type != ObjectType::ColoredImage && o.type != ObjectType::String) continue;
        if (!chain_visible(screen, int(i))) continue;
        const WorldTransform w = screen.world(int(i));
        if (w.color[3] <= 0.5f) continue;  // 0x4f5d80 übergeht Objekte mit Alpha 0
        if (o.type == ObjectType::String)
            string_quads(screen, int(i), w, assets, area, w.depth, int(i), sequence, quads, strings[i]);
        else
            image_quads(screen, int(i), w, assets, area, w.depth, int(i), sequence, quads);
    }
    std::sort(quads.begin(), quads.end(), [](const Quad& a, const Quad& b) {
        if (a.depth != b.depth) return a.depth > b.depth;
        if (a.order != b.order) return a.order > b.order;
        return a.sequence < b.sequence;
    });
    draw_quads(quads);
}

}  // namespace nfsu::hud
