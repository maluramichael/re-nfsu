#include "frontend/menu_mouse.h"

#include <algorithm>

#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "gfx/texture_cache.h"

namespace nfsu::frontend {
namespace {

MenuRect joined(const MenuRect& a, const MenuRect& b) {
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}

// Box in the space of the object, turned and scaled to the screen.
MenuRect on_screen(const WorldTransform& w, const TextBox& box) {
    const float xs[4] = {box.x0, box.x1, box.x1, box.x0}, ys[4] = {box.y0, box.y0, box.y1, box.y1};
    MenuRect r;
    for (int i = 0; i < 4; ++i) {
        const float x = w.origin_x + w.axis_x[0] * xs[i] + w.axis_y[0] * ys[i];
        const float y = w.origin_y + w.axis_x[1] * xs[i] + w.axis_y[1] * ys[i];
        r = i == 0 ? MenuRect{x, y, x, y} : joined(r, {x, y, x, y});
    }
    return r;
}

}  // namespace

MenuPointer menu_pointer(const MouseState& mouse, const ScreenRect& screen) {
    MenuPointer p;
    if (screen.w <= 0 || screen.h <= 0) return p;
    p.drag_x = float(mouse.drag_x) * float(kVirtualWidth) / screen.w;
    p.drag_y = float(mouse.drag_y) * float(kVirtualHeight) / screen.h;
    p.wheel = mouse.wheel;
    if (!mouse.inside) return p;
    p.x = (float(mouse.x) + 0.5f - screen.x) * float(kVirtualWidth) / screen.w - float(kVirtualWidth) * 0.5f;
    p.y = (float(mouse.y) + 0.5f - screen.y) * float(kVirtualHeight) / screen.h - float(kVirtualHeight) * 0.5f;
    p.inside = MenuRect{-320, -240, 320, 240}.contains(p.x, p.y);
    p.moved = p.inside && mouse.moved;
    p.clicked = p.inside && mouse.clicked;
    return p;
}

std::optional<MenuRect> MenuMouse::rect(const PackagePlayer& player, int object) const {
    if (object < 0 || size_t(object) >= player.object_count()) return std::nullopt;
    const FengObject& o = player.package().objects[size_t(object)];
    if (o.type == ObjectType::Image || o.type == ObjectType::ColoredImage) {
        const ObjectData& d = player.state(size_t(object)).data;
        const float hx = d.f(data_offset::Size) * 0.5f, hy = d.f(data_offset::Size + 1) * 0.5f;
        return on_screen(player.world(object), {-hx, -hy, hx, hy});
    }
    if (o.type == ObjectType::String) {
        const std::optional<TextBox> box = text_box(player, object, fonts_, language_);
        if (!box) return std::nullopt;
        return on_screen(player.world(object), *box);
    }
    std::optional<MenuRect> all;
    for (size_t i = 0; i < player.object_count(); ++i) {
        if (player.package().objects[i].parent != object) continue;
        if (const std::optional<MenuRect> r = rect(player, int(i))) all = all ? joined(*all, *r) : *r;
    }
    return all;
}

bool MenuMouse::in_rect(const PackagePlayer& player, int object) const {
    if (!pointer_.inside) return false;
    const std::optional<MenuRect> r = rect(player, object);
    return r && r->contains(pointer_.x, pointer_.y);
}

bool MenuMouse::in_rect(const PackagePlayer& player, const std::string& name) const {
    return in_rect(player, find_named(player, name));
}

bool MenuMouse::over(const PackagePlayer& player, int object) const {
    for (int p = object; p >= 0; p = player.package().objects[size_t(p)].parent)
        if (!player.state(size_t(p)).visible) return false;
    return in_rect(player, object);
}

bool MenuMouse::over(const PackagePlayer& player, const std::string& name) const {
    return over(player, find_named(player, name));
}

int MenuMouse::button(const PackagePlayer& player) const {
    const std::vector<int> all = player.buttons();
    const auto hit = std::find_if(all.begin(), all.end(), [&](int b) { return in_rect(player, b); });
    return hit == all.end() ? -1 : *hit;
}

std::optional<MenuKey> MenuMouse::arrow(const PackagePlayer& player) const {
    constexpr struct {
        const char* object;
        MenuKey key;
    } kArrows[] = {{"mouse_over_L", MenuKey::Left},
                   {"mouse_over_R", MenuKey::Right},
                   {"mouse_over_U", MenuKey::Up},
                   {"mouse_over_D", MenuKey::Down}};
    for (const auto& a : kArrows)
        if (over(player, a.object)) return a.key;
    return std::nullopt;
}

int MenuMouse::help_object(const PackagePlayer& player) const {
    if (!pointer_.inside) return -1;
    for (int i = 0; i < int(player.object_count()); ++i) {
        const FengObject& o = player.package().objects[size_t(i)];
        if (o.type != ObjectType::String || (o.flags & 0x10u) == 0) continue;
        if (over(player, i)) return i;
    }
    return -1;
}

void draw_menu_pointer(FengRenderer& renderer, const TextureCache& textures, const MenuPointer& pointer,
                       const ScreenRect& screen) {
    renderer.draw_image(textures.find(string_hash("PC_CURSOR")), pointer.x, pointer.y, 16, 16, screen);
}

}  // namespace nfsu::frontend
