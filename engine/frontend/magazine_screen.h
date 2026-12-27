#pragma once
// MU_UG_MagazineScreen.fng, MAGAZINES im Knotenpunkt (Show 0x4e9540, Zeichnen 0x4e8d90 mit 0x4e8b10, Tasten
// 0x4e9730): acht der 27 Magazine in zwei Spalten, gerade Zellen links. "View Magazine" öffnet die Titelseite
// (FrontEndFlow::open_cover).
#include <array>
#include <cstdint>
#include <optional>

#include "frontend/feng_player.h"
#include "frontend/menu_mouse.h"
#include "game/magazines.h"

namespace nfsu {
class Career;
}

namespace nfsu::frontend {

class MagazineScreen {
public:
    static constexpr int kCells = 8;
    enum class Move { None, Moved, Refused };

    // Texturhash des Vorschaubilds je Platz (game/magazine_cover.h).
    void set_icons(const std::array<uint32_t, kMagazineSlots>& icons) { icons_ = icons; }
    void open(const Career* career, PackagePlayer& page);
    // Pfeiltaste; bei Moved klingt der Pfeil, bei Refused (rechts oder unten am Listenende) der Ablehnton.
    Move move(int dx, int dy, PackagePlayer& page);
    // Mouse: magazine under the pointer selected; for a click the key that does the same.
    std::optional<MenuKey> point(const MenuMouse& mouse, PackagePlayer& page);
    // Das gewählte Magazin ist gewonnen.
    bool selected_owned() const;
    int selected() const { return first_ + cell_; }  // gewählter Platz
    int cell() const { return cell_; }               // 0..7
    int first() const { return first_; }             // Platz in Zelle 0, gerade

private:
    void show(PackagePlayer& page) const;
    bool owned(int slot) const;

    const Career* career_ = nullptr;
    std::array<uint32_t, kMagazineSlots> icons_{};
    int cell_ = 0, first_ = 0;
};

}  // namespace nfsu::frontend
