#include "frontend/magazine_screen.h"

#include <string>

#include "frontend/feng_text.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
constexpr int kLastFirst = kMagazineSlots - 7;  // 20: die letzte Seite hat sieben Einträge
// Textobjekte und Sprachtexte aus 0x4e8d90.
constexpr uint32_t kTitleObject = 0xf9baaa4e, kBlurbObject = 0x3df0d90a;
constexpr uint32_t kLockedName = 0xd1431c0b, kLockedBlurb = 0x4207c198;

std::string numbered(const char* prefix, int n) {
    return prefix + std::string(n < 10 ? "0" : "") + std::to_string(n);
}
}  // namespace

void MagazineScreen::open(const Career* career, PackagePlayer& page) {
    career_ = career;
    cell_ = first_ = 0;
    // Beim Öffnen versteckt das Original nur den oberen Pfeil (0x4e9689).
    show_named(page, "mouse_over_U", first_ > 1);
    show_named(page, "mouse_over_D", first_ < kLastFirst);
    show(page);
}

bool MagazineScreen::owned(int slot) const {
    return career_ && career_->has_magazine(slot);
}

bool MagazineScreen::selected_owned() const {
    return owned(first_ + cell_);
}

MagazineScreen::Move MagazineScreen::move(int dx, int dy, PackagePlayer& page) {
    Move result = Move::Moved;
    const int before = first_;
    if (dy < 0 && cell_ >= 2) {
        cell_ -= 2;
    } else if (dy < 0 && first_ > 1) {
        first_ -= 2;
    } else if (dy > 0 && cell_ >= 6 && first_ < kLastFirst) {
        first_ += 2;
    } else if (dy > 0 && cell_ == 5 && first_ == kLastFirst) {
        result = Move::Refused;
    } else if (dy > 0 && cell_ < 6) {
        cell_ += 2;
    } else if (dx < 0 && cell_ % 2 == 1) {
        cell_ -= 1;
    } else if (dx > 0 && cell_ % 2 == 0 && cell_ == 6 && first_ == kLastFirst) {
        result = Move::Refused;
    } else if (dx > 0 && cell_ % 2 == 0) {
        cell_ += 1;
    } else {
        result = Move::None;
    }
    // Auf der letzten Seite ist die achte Zelle leer, die Auswahl rückt zurück.
    if (first_ >= kLastFirst && cell_ == kCells - 1) cell_ = kCells - 2;
    // Die Pfeile setzt das Original nur nach Hoch und Runter ohne Blättern (0x4e97e7, 0x4e99dc): beide an, dann
    // der in Laufrichtung aus, wenn das Ende der Liste erreicht ist.
    if (dy != 0 && first_ == before) {
        show_named(page, "mouse_over_U", dy > 0 || first_ > 1);
        show_named(page, "mouse_over_D", dy < 0 || first_ < kLastFirst);
    }
    show(page);
    return result;
}

std::optional<MenuKey> MagazineScreen::point(const MenuMouse& mouse, PackagePlayer& page) {
    for (int i = 0; i < kCells; ++i) {
        if (!mouse.over(page, numbered("MagThumb", i + 1))) continue;
        if (i != cell_) {
            cell_ = i;
            show(page);
        }
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    return mouse.clicked() ? mouse.arrow(page) : std::nullopt;
}

void MagazineScreen::show(PackagePlayer& page) const {
    for (int i = 0; i < kCells; ++i) {
        const int slot = first_ + i, n = i + 1;
        const bool used = slot < kMagazineSlots, have = used && owned(slot);
        show_named(page, numbered("Cursor", n), i == cell_);
        const std::string number = numbered("Mag_Number_", n);
        set_named_text(page, number, std::to_string(slot + 1).insert(0, slot < 9 ? "0" : ""));
        show_named(page, number, used);
        show_named(page, numbered("MagThumb", n), used);
        show_named(page, numbered("mag_corner_", n), used);
        const int icon = find_named(page, numbered("Mag_Icons_Header_", n));
        if (icon >= 0) {
            if (have) page.set_texture(icon, icons_[size_t(slot)]);
            page.set_visible(icon, have);
        }
        show_named(page, numbered("locked_icon_", n), used && !have);
    }
    const int title = page.package().find_object(kTitleObject), blurb = page.package().find_object(kBlurbObject);
    const bool have = selected_owned();
    if (title >= 0) page.set_label(title, have ? magazine_name_key(first_ + cell_) : kLockedName);
    if (blurb >= 0) page.set_label(blurb, have ? magazine_blurb_key(first_ + cell_) : kLockedBlurb);
}

}  // namespace nfsu::frontend
