#include "frontend/feng_renderer.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "frontend/feng_renderer_detail.h"
#include "gfx/color.h"
#include "gfx/sprite.h"
#include "gfx/texture_cache.h"

namespace nfsu::frontend {
namespace {

using detail::DrawItem;
using detail::Quad;
using detail::Vertex;

// Virtueller FEng-Schirm (PC): 640 x 480, Ursprung Mitte. Beleg: die Menüknöpfe in MU_Main_PC.fng liegen
// bei x 260 rechtsbündig, die Leiste MenuBacking_6 beginnt bei x = -322, also am linken Rand.
constexpr float kScreenW = 640, kScreenH = 480;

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

const Font* font_of(const PackagePlayer& player, int i, const std::vector<Font>* fonts) {
    const FengObject& o = player.package().objects[size_t(i)];
    if (o.resource < 0 || size_t(o.resource) >= player.package().resources.size() || !fonts) return nullptr;
    return find_font(*fonts, player.package().resources[size_t(o.resource)].name_hash);
}

std::vector<std::u16string> text_lines(const PackagePlayer& player, int i, const Font& font,
                                       const LanguageTable* language) {
    const FengObject& o = player.package().objects[size_t(i)];
    return wrap(split_lines(object_text(o, player.state(size_t(i)), language)), font, float(o.max_width));
}

// Justification FUN_004f48b0: bit 0 x - width / 2, bit 1 x - width, bit 2 y - height / 2, bit 3 y - height.
float line_left(const FengObject& o, float width) {
    return (o.justification & 1) ? -0.5f * width : (o.justification & 2) ? -width : 0.0f;
}

float text_height(const FengObject& o, const Font& font, size_t lines) {
    return float(lines) * font.line_height + float(lines - 1) * float(o.leading);
}

float text_top(const FengObject& o, float height) {
    return (o.justification & 4) ? -0.5f * height : (o.justification & 8) ? -height : 0.0f;
}

// How far a line has to be squeezed to keep inside ObjectState::fit_width.
float squeeze(const ObjectState& state, float width) {
    return state.fit_width > 0 && width > state.fit_width ? state.fit_width / width : 1.0f;
}

// Texts of the console versions that the PC version never draws (label hashes at 0x4f274a): Help, Accept,
// Customize Car, Customize Mode, two without a text, Keyboard, Back, Color Vinyl, SELECT, Exit, View Magazine.
bool console_only(uint32_t label) {
    constexpr uint32_t kLabels[] = {0x00169268, 0x4f876b6f, 0x5d6a55a6, 0x3825db8f, 0x15417b53, 0x02e8dfc7,
                                    0xa877a234, 0x001335f0, 0x2616b630, 0x93b5083a, 0xc51937ab, 0x1cb516e6};
    return std::find(std::begin(kLabels), std::end(kLabels), label) != std::end(kLabels);
}

void string_quads(const PackagePlayer& player, int i, const WorldTransform& w, const FengAssets& a,
                  const ScreenRect& screen, std::vector<Quad>& out) {
    const FengObject& o = player.package().objects[i];
    const ObjectState& st = player.state(i);
    if (!st.has_text && console_only(st.label_hash)) return;
    const Font* font = font_of(player, i, a.fonts);
    if (!font) return;
    GfxTexture* tex = a.textures->find(font->texture_hash);
    uint32_t tex_w = 0, tex_h = 0;
    texture_size(tex, tex_w, tex_h);
    if (tex_w == 0 || tex_h == 0) return;
    const float tw = float(tex_w), th = float(tex_h);

    const std::vector<std::u16string> lines = text_lines(player, i, *font, a.language);
    const float step = font->line_height + float(o.leading);
    float y = text_top(o, text_height(o, *font, lines.size()));
    const float sx = st.data.f(data_offset::Size), sy = st.data.f(data_offset::Size + 1);
    const Color color = to_d3d(w.color);
    const Mapper m(w, screen);
    for (const std::u16string& line : lines) {
        const float width = font->line_width(line);
        const float left = line_left(o, width), kx = sx * squeeze(st, width);
        for (const auto& [g, at] : font->place(line)) {
            if (g->width > 0 && g->height > 0) {
                // FUN_004f4790: Viereck ab (x + Versatz x, y + Versatz y), Breite mindestens 4 (Speed.exe
                // 0x6cc908 = 4.0), UV mit einem Texel Rand: (u - 1) / B bis (u + Breite + 1) / B.
                const float x0 = left + at + g->x_offset, y0 = y + g->y_offset;
                const float x1 = x0 + std::max(float(g->width), 4.0f), y1 = y0 + g->height;
                const GlyphUv uv = glyph_uv(*g, tw, th);  // halber Texel Rand statt ganzer (frontend/font.h)
                const float u0 = uv.u0, v0 = uv.v0, u1 = uv.u1, v1 = uv.v1;
                Quad q;
                q.texture = tex;
                m.put(q.v[0], x0 * kx, y0 * sy, color, u0, v0);
                m.put(q.v[1], x1 * kx, y0 * sy, color, u1, v0);
                m.put(q.v[2], x1 * kx, y1 * sy, color, u1, v1);
                m.put(q.v[3], x0 * kx, y1 * sy, color, u0, v1);
                out.push_back(q);
            }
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

std::optional<TextBox> text_box(const PackagePlayer& player, int object, const std::vector<Font>* fonts,
                                const LanguageTable* language) {
    const Font* font = font_of(player, object, fonts);
    if (!font) return std::nullopt;
    const FengObject& o = player.package().objects[size_t(object)];
    const ObjectData& d = player.state(size_t(object)).data;
    const std::vector<std::u16string> lines = text_lines(player, object, *font, language);
    float width = 0;
    for (const std::u16string& line : lines) width = std::max(width, font->line_width(line));
    if (width <= 0) return std::nullopt;
    const float height = text_height(o, *font, lines.size());
    const float sx = d.f(data_offset::Size) * squeeze(player.state(size_t(object)), width);
    const float sy = d.f(data_offset::Size + 1);
    const float x = line_left(o, width), y = text_top(o, height);
    return TextBox{x * sx, y * sy, (x + width) * sx, (y + height) * sy};
}

FengRenderer::FengRenderer(GfxDevice* device) : device_(device) {}
FengRenderer::~FengRenderer() = default;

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

    draw_items(items, screen);
}

void FengRenderer::draw_image(GfxTexture* texture, float x, float y, float width, float height,
                              const ScreenRect& screen) {
    const Mapper m(WorldTransform(), screen);
    const Color white = color_argb(255, 255, 255, 255);
    Quad q{};
    q.texture = texture;
    m.put(q.v[0], x, y, white, 0, 0);
    m.put(q.v[1], x + width, y, white, 1, 0);
    m.put(q.v[2], x + width, y + height, white, 1, 1);
    m.put(q.v[3], x, y + height, white, 0, 1);
    draw_items({DrawItem{0, 0, {q}}}, screen);
}

}  // namespace nfsu::frontend
