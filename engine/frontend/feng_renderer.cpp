#include "frontend/feng_renderer.h"
#if NFSU_D3D9
#include "gfx/screen_states.h"
#endif

#include <algorithm>
#include <cmath>

#include "gfx/color.h"
#include "gfx/texture_cache.h"
#if !NFSU_D3D9
#include "gfx/native_render.h"
#include "gfx/native_sprite.h"
#endif

namespace nfsu::frontend {
namespace {

#if NFSU_D3D9
struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};
constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
#else
using Vertex = gfx::SpriteVertex;
#endif

// Virtueller FEng-Schirm (PC): 640 x 480, Ursprung Mitte. Beleg: die Menüknöpfe in MU_Main_PC.fng liegen
// bei x 260 rechtsbündig, die Leiste MenuBacking_6 beginnt bei x = -322, also am linken Rand.
constexpr float kScreenW = 640, kScreenH = 480;

struct Quad {
    GfxTexture* texture;
    Vertex v[4];  // oben links, oben rechts, unten rechts, unten links
};

struct DrawItem {
    float depth;
    int order;
    std::vector<Quad> quads;
};

// Farbe B, G, R, A (0..255) -> D3DCOLOR. Reihenfolge B, G, R: die Leisten mit (192, 128, 0) erscheinen
// im Spiel blau (Caliko06 docs/media/garage.png zeigt die Originaldarstellung).
Color to_d3d(const float c[4]) {
    auto ch = [](float v) { return uint32_t(std::lround(std::min(255.0f, std::max(0.0f, v)))); };
    return color_argb(ch(c[3]), ch(c[2]), ch(c[1]), ch(c[0]));
}

class Mapper {
public:
    // screen: Lage des virtuellen Schirms im Bildpuffer (gfx/viewport.h ui_rect, ein Faktor für beide Achsen).
    Mapper(const WorldTransform& w, const ScreenRect& screen)
        : w_(w), ox_(screen.x), oy_(screen.y), sx_(screen.w / kScreenW), sy_(screen.h / kScreenH) {}

    // Punkt im Objektraum (Pixel des virtuellen Schirms) -> Bildpuffer.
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

bool chain_visible(const PackagePlayer& player, int object) {
    for (int p = object; p >= 0; p = player.package().objects[p].parent)
        if (!player.state(p).visible) return false;
    return true;
}

void image_quads(const PackagePlayer& player, int i, const WorldTransform& w, const FengAssets& a,
                 const ScreenRect& screen, std::vector<Quad>& out) {
    const FengObject& o = player.package().objects[i];
    const ObjectData& d = player.state(i).data;
    GfxTexture* const fallback = a.textures->find(0);  // weiße Ersatztextur
    GfxTexture* tex = fallback;
    if (o.resource >= 0 && size_t(o.resource) < player.package().resources.size()) {
        const Resource& r = player.package().resources[o.resource];
        if (r.kind == Resource::Texture) tex = a.textures->find(r.name_hash);
    }
    if (const uint32_t h = player.state(i).texture_hash) {
        GfxTexture* code_tex = a.textures->find(h);
        if (code_tex != fallback) tex = code_tex;  // fehlt die Textur, bleibt die aus dem Paket
    }
    // FEObject::GetTopLeft 0x4f6d10: oben links = Position - Size * 0.5 (0.5 = Speed.exe 0x6cc7dc).
    const float hx = d.f(data_offset::Size) * 0.5f, hy = d.f(data_offset::Size + 1) * 0.5f;
    const float u0 = d.f(data_offset::UpperLeft), v0 = d.f(data_offset::UpperLeft + 1);
    const float u1 = d.f(data_offset::LowerRight), v1 = d.f(data_offset::LowerRight + 1);
    Color col[4];
    if (o.type == ObjectType::ColoredImage && o.data_dwords >= data_offset::CornerColors + 16) {
        for (int k = 0; k < 4; ++k) {
            float c[4];
            for (int ch = 0; ch < 4; ++ch)
                c[ch] = w.color[ch] *
                        std::min(255.0f, std::max(0.0f, float(d.i(data_offset::CornerColors + 4 * k + ch)))) / 255.0f;
            col[k] = to_d3d(c);
        }
    } else {
        for (Color& c : col) c = to_d3d(w.color);
    }
    const Mapper m(w, screen);
    Quad q;
    q.texture = tex;
    m.put(q.v[0], -hx, -hy, col[0], u0, v0);
    m.put(q.v[1], hx, -hy, col[1], u1, v0);
    m.put(q.v[2], hx, hy, col[2], u1, v1);
    m.put(q.v[3], -hx, hy, col[3], u0, v1);
    out.push_back(q);
}

// Zeilen eines Texts: '^' und '\n' brechen um (FUN_004f48b0), "$$" ist ein '$', ein einzelnes '$' ohne
// vorheriges "$$" beendet den Text (dort steht im Spiel ein Tastensymbol wie $JOY_EVENT_FENG_SELECT$).
// 0x99 -> U+2122, 0x9c -> U+0153 wie in FUN_004f4d00.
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
        if (c > 0xff7f) c = char16_t(c & 0xff);
        if (c == 0x99) c = 0x2122;
        if (c == 0x9c) c = 0x153;
        lines.back().push_back(c);
    }
    return lines;
}

// Umbruch an Leerzeichen, wenn eine Zeile breiter als 'Sw' ist (FUN_004f4d00 mit Breitengrenze).
std::vector<std::u16string> wrap(const std::vector<std::u16string>& lines, const Font& font, float max_width) {
    if (max_width <= 0) return lines;
    std::vector<std::u16string> out;
    for (const std::u16string& line : lines) {
        std::u16string cur;
        size_t pos = 0;
        while (pos <= line.size()) {
            const size_t space = std::min(line.find(u' ', pos), line.size());
            const std::u16string word = line.substr(pos, space - pos);
            const std::u16string candidate = cur.empty() ? word : cur + u' ' + word;
            if (!cur.empty() && font.line_width(candidate) > max_width) {
                out.push_back(cur);
                cur = word;
            } else {
                cur = candidate;
            }
            pos = space + 1;
        }
        out.push_back(cur);
    }
    return out;
}

void string_quads(const PackagePlayer& player, int i, const WorldTransform& w, const FengAssets& a,
                  const ScreenRect& screen, std::vector<Quad>& out) {
    const FengObject& o = player.package().objects[i];
    const ObjectState& st = player.state(i);
    if (o.resource < 0 || size_t(o.resource) >= player.package().resources.size() || !a.fonts) return;
    const Resource& r = player.package().resources[o.resource];
    const Font* font = find_font(*a.fonts, r.name_hash);
    if (!font) return;
    GfxTexture* tex = a.textures->find(font->texture_hash);
    uint32_t tex_w = 0, tex_h = 0;
    texture_size(tex, tex_w, tex_h);
    if (tex_w == 0 || tex_h == 0) return;
    const float tw = float(tex_w), th = float(tex_h);

    const std::vector<std::u16string> lines =
        wrap(split_lines(object_text(o, st, a.language)), *font, float(o.max_width));
    const float step = font->line_height + float(o.leading);
    const float total = float(lines.size()) * font->line_height + float(lines.size() - 1) * float(o.leading);
    // Ausrichtung FUN_004f48b0: Bit 0 x - Breite / 2, Bit 1 x - Breite, Bit 2 y - Höhe / 2, Bit 3 y - Höhe.
    float y = (o.justification & 4) ? -0.5f * total : (o.justification & 8) ? -total : 0.0f;
    const float sx = st.data.f(data_offset::Size), sy = st.data.f(data_offset::Size + 1);
    const Color color = to_d3d(w.color);
    const Mapper m(w, screen);
    for (const std::u16string& line : lines) {
        const float lw = font->line_width(line);
        float x = (o.justification & 1) ? -0.5f * lw : (o.justification & 2) ? -lw : 0.0f;
        for (char16_t c : line) {
            const Glyph* g = font->find(c);
            if (!g) continue;
            if (g->width > 0 && g->height > 0) {
                // FUN_004f4790: Viereck ab (x + Versatz x, y + Versatz y), Breite mindestens 4 (Speed.exe
                // 0x6cc908 = 4.0), UV mit einem Texel Rand: (u - 1) / B bis (u + Breite + 1) / B.
                const float x0 = x + g->x_offset, y0 = y + g->y_offset;
                const float x1 = x0 + std::max(float(g->width), 4.0f), y1 = y0 + g->height;
                const GlyphUv uv = glyph_uv(*g, tw, th);  // halber Texel Rand statt ganzer (frontend/font.h)
                const float u0 = uv.u0, v0 = uv.v0, u1 = uv.u1, v1 = uv.v1;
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

std::u16string object_text(const FengObject& object, const ObjectState& state, const LanguageTable* language) {
    if (state.has_text) return state.text;
    if (language && state.label_hash != 0)
        if (const std::u16string* s = language->find(state.label_hash)) return *s;
    return object.text;
}

FengRenderer::FengRenderer(GfxDevice* device) : device_(device) {}
#if !NFSU_D3D9
FengRenderer::~FengRenderer() = default;
#endif

void FengRenderer::draw(const PackagePlayer& player, const FengAssets& assets, const ScreenRect& screen) {
    if (!assets.textures) return;
    std::vector<DrawItem> items;
    for (size_t i = 0; i < player.object_count(); ++i) {
        const FengObject& o = player.package().objects[i];
        if (o.type != ObjectType::Image && o.type != ObjectType::ColoredImage && o.type != ObjectType::String) continue;
        if (!chain_visible(player, int(i))) continue;
        const WorldTransform w = player.world(int(i));
        if (w.color[3] <= 0.5f) continue;  // 0x4f5d80 übergeht Objekte mit Alpha 0
        DrawItem item{w.depth, int(i), {}};
        if (o.type == ObjectType::String)
            string_quads(player, int(i), w, assets, screen, item.quads);
        else
            image_quads(player, int(i), w, assets, screen, item.quads);
        if (!item.quads.empty()) items.push_back(std::move(item));
    }
    // Größte Tiefe zuerst; bei gleicher Tiefe zuerst das spätere Objekt (stabiler Radixsort aufsteigend,
    // vom Ende her gezeichnet).
    std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) {
        return a.depth != b.depth ? a.depth > b.depth : a.order > b.order;
    });

#if !NFSU_D3D9
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(*device_, true, gfx::SpriteMode::Modulate);
    const render::Viewport vp = device_->viewport();
    const int clip_x = int((std::max)(screen.x, float(vp.x)));
    const int clip_y = int((std::max)(screen.y, float(vp.y)));
    const int clip_x1 = int((std::min)(screen.x + screen.w, float(vp.x + vp.width)));
    const int clip_y1 = int((std::min)(screen.y + screen.h, float(vp.y + vp.height)));
    device_->set_scissor(clip_x, clip_y, clip_x1 - clip_x, clip_y1 - clip_y);
    device_->set_scissor_enabled(true);
    std::vector<Vertex> batch;
    GfxTexture* batch_texture = nullptr;
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    auto flush = [&]() {
        if (batch.empty()) return;
        sprite_->draw(batch_texture, sampler, batch.data(), uint32_t(batch.size()));
        batch.clear();
    };
    for (const DrawItem& item : items) {
        for (const Quad& q : item.quads) {
            if (q.texture != batch_texture) {
                flush();
                batch_texture = q.texture;
            }
            batch.insert(batch.end(), {q.v[0], q.v[1], q.v[2], q.v[0], q.v[2], q.v[3]});
        }
    }
    flush();
    device_->set_scissor_enabled(false);
#else
    IDirect3DDevice9* d = device_;
    // Einfaches MODULATE mit voller Vertexfarbe. WHITE16X16 hat Texel 0x80808080 (GLOBALB.BUN), die Leisten
    // werden dadurch dunkel. Das passt zur Originaldarstellung: in Caliko06 docs/media/garage.png hat die
    // obere Leiste von MU_HorizontalBrowserBack etwa RGB (15, 51, 68); mit MODULATE2X käme (0, 128, 193).
    set_screen_states(d, D3DTOP_MODULATE);
    d->SetFVF(kFvf);
    // Auf das Rechteck der Oberfläche beschneiden: Die Pakete halten Objekte außerhalb von 640x480 bereit
    // (Platzhalter wie "lay menubar"), die auf einem Breitbild sonst neben dem 4:3-Bild stünden.
    D3DVIEWPORT9 vp;
    d->GetViewport(&vp);
    const RECT clip = {LONG((std::max)(screen.x, float(vp.X))), LONG((std::max)(screen.y, float(vp.Y))),
                       LONG((std::min)(screen.x + screen.w, float(vp.X + vp.Width))),
                       LONG((std::min)(screen.y + screen.h, float(vp.Y + vp.Height)))};
    d->SetScissorRect(&clip);
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    // Vierecke mit gleicher Textur in einer Dreiecksliste zeichnen: gleiche Dreiecke in gleicher
    // Reihenfolge, aber ein Zeichenaufruf statt einem je Viereck.
    std::vector<Vertex> batch;
    GfxTexture* batch_texture = nullptr;
    auto flush = [&]() {
        if (batch.empty()) return;
        d->SetTexture(0, batch_texture);
        d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch.size() / 3), batch.data(), sizeof(Vertex));
        batch.clear();
    };
    for (const DrawItem& item : items) {
        for (const Quad& q : item.quads) {
            if (q.texture != batch_texture) {
                flush();
                batch_texture = q.texture;
            }
            batch.insert(batch.end(), {q.v[0], q.v[1], q.v[2], q.v[0], q.v[2], q.v[3]});
        }
    }
    flush();
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    d->SetTexture(0, nullptr);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
#endif
}

}  // namespace nfsu::frontend
