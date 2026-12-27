#pragma once
// PC_menubar.fng, the bar at the bottom left that the original lays over its screens (0x4f7f60): BACK, NEXT, QUIT and
// one more entry per screen. A screen asks for it with the object "DisplayMenuBar" and names its entries with objects
// called "<entry>_tag" (0x4f8000, 0x4e6ac0). This is how the mouse goes back: no package answers to the right button.
#include <cstdint>
#include <memory>
#include <optional>

#include "frontend/feng_player.h"
#include "frontend/menu_mouse.h"

namespace nfsu::frontend {

// What a click on the bar means (0x4e7320). Extra is the third key of a screen: customize, defaults, decal colour.
enum class BarAction { Back, Next, Quit, Extra, DeleteProfile };

class MenuBar {
public:
    // nullptr when the screen has no bar. Hides the console help of the screen below it (0x4f7f60).
    static std::unique_ptr<MenuBar> for_screen(const FengPackage* bar, PackagePlayer& screen);

    explicit MenuBar(const FengPackage& bar) : player_(bar) {}

    const PackagePlayer& player() const { return player_; }
    void update(double dt_ms) { player_.update(float(dt_ms)); }
    bool has(BarAction action) const;
    // Entry of an action that does nothing here.
    void hide(BarAction action);
    // Lights the entry under the pointer; returns it.
    std::optional<BarAction> point(const MenuMouse& mouse);

private:
    void send(int entry, uint32_t message);

    PackagePlayer player_;
    unsigned shown_ = 0;  // bit per entry of the table in menu_bar.cpp
    int lit_ = -1;
};

// "QUIT TO WINDOWS ?" with Cancel chosen, as QUIT of the bar opens it (GenericDialog.fng, 0x4e7320).
std::unique_ptr<PackagePlayer> quit_question(const FengPackage& dialog);
// Left and right choose the answer; true when the key was one of them.
bool choose_answer(PackagePlayer& question, MenuKey key);
// The chosen answer is OK.
bool answer_is_ok(const PackagePlayer& question);

}  // namespace nfsu::frontend
