#include "frontend/trax_screen.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

constexpr int kRows = 4;
constexpr const char* kLit = "HighLight";  // scripts of a row
constexpr const char* kDark = "UnHighLight";
constexpr uint32_t kSequential = 0x0197392b, kRandom = 0x1a4e8ad1;
constexpr uint32_t kModeLabels[] = {0x9cce9f86, 0x36a174a0, 0x36a42006, 0x9cce64c4};  // Off, Menu, Race, All

// The texts of a row; album is the fourth column of the song table, which this engine does not carry.
constexpr const char* kRowTexts[] = {"ArtistName_DATA_0", "TrackTitle_DATA_0", "AlbumTitle_DATA_0", "ToggleOnOff_0"};

std::string row_name(const char* prefix, int row) {
    return prefix + std::to_string(row + 1);
}

void run(PackagePlayer& player, const std::string& object, const char* script) {
    const int o = find_named(player, object);
    if (o >= 0) player.run_script(o, feng_hash(script));
}

void run_row(PackagePlayer& player, int row, const char* script) {
    for (const char* n : kRowTexts) run(player, row_name(n, row), script);
}

void light(PackagePlayer& player, int row, const char* script) {  // the row with its number and background
    run_row(player, row, script);
    for (const char* n : {"TrackNumber_DATA_0", "trax_backing_0"}) run(player, row_name(n, row), script);
}

// A music folder with fewer songs than rows.
void hide_row(PackagePlayer& player, int row) {
    for (const char* n : kRowTexts) hide_named(player, row_name(n, row));
    for (const char* n : {"TrackNumber_DATA_0", "trax_backing_0"}) hide_named(player, row_name(n, row));
    for (const char* n : {"Left_button_0", "Right_button_0"}) hide_named(player, n + std::to_string(row + 3));
}

}  // namespace

void TraxScreen::open(PackagePlayer& player, const LanguageTable& language, const SongList& list) {
    selected_ = top_ = 0;
    grabbed_ = false;
    own_ = list.own;
    // Texts of the console's help line and of its shoulder buttons.
    for (const char* n : {"HelpIcon", "help", "ConduitMdITC_TT14i", "arrow6", "arrow7", "White16x20", "White16x21",
                          "JOYEVENT", "R_L_TRIGGERS", "TrackTitle_DATA_06"})
        hide_prefixed(player, n);
    if (own_)  // no order and no play mode to choose
        for (const char* n :
             {"Move_Track", "UP_scrolling_arrow01", "DOWN_scrolling_arrow01", "Left_button_01", "Right_button_01"})
            hide_named(player, n);
    show(player, language, list);
    light(player, 0, kLit);
}

void TraxScreen::show(PackagePlayer& player, const LanguageTable& language, const SongList& list) const {
    const int mode = find_named(player, "TrackMode_Type");
    if (mode >= 0) player.set_label(mode, list.random ? kRandom : kSequential);
    for (int row = 0; row < kRows; ++row) {
        const size_t place = size_t(top_ + row);
        if (place < list.entries.size())
            show_row(row, player, language, list.entries[place]);
        else
            hide_row(player, row);
    }
}

void TraxScreen::show_row(int row, PackagePlayer& player, const LanguageTable& language, const SongEntry& entry) const {
    const SongText text = size_t(entry.song) < songs_.size() ? songs_[size_t(entry.song)] : SongText{};
    char number[12];  // any int fits, gcc checks it
    std::snprintf(number, sizeof(number), "%02d", top_ + row + 1);
    set_named_text(player, row_name("TrackNumber_DATA_0", row), std::string(number));
    set_named_text(player, row_name("ArtistName_DATA_0", row), text.artist);
    set_named_text(player, row_name("TrackTitle_DATA_0", row), text.title);
    set_named_text(player, row_name("AlbumTitle_DATA_0", row), std::string());
    set_named_text(player, row_name("ToggleOnOff_0", row),
                   language_text(language, kModeLabels[size_t(entry.mode)], u""));
}

void TraxScreen::select(int place, PackagePlayer& player) {
    light(player, selected_ - top_, kDark);
    selected_ = place;
    top_ = std::clamp(top_, selected_ - kRows + 1, selected_);
    light(player, selected_ - top_, kLit);
}

// One place up or down, no wrap (0x4f9060); a grabbed song goes along. true: the order has changed.
bool TraxScreen::step(int delta, PackagePlayer& player, SongList& list) {
    run(player, delta < 0 ? "UP_scrolling_arrow" : "DOWN_scrolling_arrow", "pressed");
    const int to = std::clamp(selected_ + delta, 0, int(list.entries.size()) - 1);
    const bool held = grabbed_;
    grabbed_ = false;
    if (to == selected_) {
        if (held) light(player, selected_ - top_, kLit);
        return false;
    }
    if (held) std::swap(list.entries[size_t(selected_)], list.entries[size_t(to)]);
    select(to, player);
    if (held) run_row(player, selected_ - top_, "Release");
    return held;
}

std::optional<MenuKey> TraxScreen::point(const MenuMouse& mouse, PackagePlayer& player, bool& picked) {
    if (!mouse.clicked()) return std::nullopt;
    if (mouse.in_rect(player, "Left_button_01") || mouse.in_rect(player, "Right_button_01")) return MenuKey::Accept;
    if (mouse.in_rect(player, "UP_scrolling_arrow")) return MenuKey::Up;
    if (mouse.in_rect(player, "DOWN_scrolling_arrow")) return MenuKey::Down;
    const bool up = mouse.in_rect(player, "UP_scrolling_arrow01");
    if (up || mouse.in_rect(player, "DOWN_scrolling_arrow01")) {
        if (own_) return std::nullopt;
        grabbed_ = true;
        return up ? MenuKey::Up : MenuKey::Down;
    }
    for (int row = 0; row < kRows; ++row) {
        if (top_ + row == selected_) {  // the arrows of the other rows do nothing in the original
            if (mouse.in_rect(player, "Left_button_0" + std::to_string(row + 3))) return MenuKey::Left;
            if (mouse.in_rect(player, "Right_button_0" + std::to_string(row + 3))) return MenuKey::Right;
        } else if (mouse.over(player, row_name("trax_backing_0", row))) {
            if (grabbed_) run_row(player, selected_ - top_, "Release");
            grabbed_ = false;
            select(top_ + row, player);
            picked = true;
            return std::nullopt;
        }
    }
    return std::nullopt;
}

bool TraxScreen::press(MenuKey key, PackagePlayer& player, const LanguageTable& language, SongList& list) {
    if (own_ && (key == MenuKey::Accept || key == MenuKey::Customize)) return false;
    bool changed = false;
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            changed = step(key == MenuKey::Up ? -1 : 1, player, list);
            break;
        case MenuKey::Left:
        case MenuKey::Right: {
            SongMode& mode = list.entries[size_t(selected_)].mode;
            mode = SongMode((int(mode) + (key == MenuKey::Left ? 3 : 1)) % 4);
            changed = true;
            break;
        }
        case MenuKey::Accept:
            list.random = !list.random;
            changed = true;
            break;
        case MenuKey::Customize:
            grabbed_ = !grabbed_;
            run_row(player, selected_ - top_, grabbed_ ? "Grab" : "Release");
            break;
        case MenuKey::Back:
        case MenuKey::Delete:
        case MenuKey::Quit:
        case MenuKey::Tutorial:
            return false;
    }
    show(player, language, list);
    return changed;
}

}  // namespace nfsu::frontend
