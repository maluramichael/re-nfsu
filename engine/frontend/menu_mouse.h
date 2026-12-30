#pragma once
// Mouse in the FEng menus: from the pixel of the window to the menu screen, and what lies under the pointer. The
// original asks the same questions in 0x4f7660 (is the pointer over an object) with the rectangle of 0x4f76c0: a
// picture is its position plus and minus half its size, a text its drawn width and height, a group the union of its
// children, edges included. Which click does what is up to the screens (docs/frontend/mouse.md).
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "frontend/menu_key.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace nfsu {
class TextureCache;
}

namespace nfsu::frontend {

class FengRenderer;

// Pointer on the menu screen (640 x 480, origin in the middle, y down).
struct MenuPointer {
    float x = 0, y = 0;
    bool inside = false;           // over the menu screen, not over the borders
    bool moved = false;            // only a moving pointer selects, as in 0x4eff20
    bool clicked = false;          // the original acts when the button goes down (0x7064b2)
    float drag_x = 0, drag_y = 0;  // way with the button held, also when it left the menu screen
    bool wheel = false;
};

// The one conversion: the inverse of the renderer (Mapper in feng_renderer.cpp), through the middle of the pixel.
MenuPointer menu_pointer(const MouseState& mouse, const ScreenRect& screen);

struct MenuRect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool contains(float x, float y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

// The pointer together with what is needed to measure texts.
class MenuMouse {
public:
    MenuMouse(const MenuPointer& pointer, const std::vector<Font>* fonts, const LanguageTable* language)
        : pointer_(pointer), fonts_(fonts), language_(language) {}

    const MenuPointer& pointer() const { return pointer_; }
    bool clicked() const { return pointer_.clicked; }
    std::optional<MenuRect> rect(const PackagePlayer& player, int object) const;
    // Pointer over the object, whether it is shown or not (fields that only show their selected state).
    bool in_rect(const PackagePlayer& player, int object) const;
    bool in_rect(const PackagePlayer& player, const std::string& name) const;
    // The same for objects on the screen: hidden ones do not count.
    bool over(const PackagePlayer& player, int object) const;
    bool over(const PackagePlayer& player, const std::string& name) const;
    // First button of the package under the pointer, -1 for none.
    int button(const PackagePlayer& player) const;
    // mouse_over_L, _R, _U, _D of the package (HandleArrowMouseClicks 0x4f7d30).
    std::optional<MenuKey> arrow(const PackagePlayer& player) const;
    // First visible string object with the tooltip flag 0x10 under the pointer in this package, -1 for none.
    int help_object(const PackagePlayer& player) const;

private:
    MenuPointer pointer_;
    const std::vector<Font>* fonts_;
    const LanguageTable* language_;
};

// PC_CURSOR (GLOBALB.BUN) in its own size of 16 x 16, its tip at the pointer (0x4f3030).
void draw_menu_pointer(FengRenderer& renderer, const TextureCache& textures, const MenuPointer& pointer,
                       const ScreenRect& screen);

}  // namespace nfsu::frontend
