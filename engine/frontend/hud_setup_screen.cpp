#include "frontend/hud_setup_screen.h"

#include <string>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kTitle = 0x16175623;  // "Setup Player HUD"
constexpr uint32_t kOn = 0x63c, kOff = 0xccfa;
// What a row gets for the arrow keys; it lights its arrow and hands them to the screen.
constexpr uint32_t kLeft = 0x9120409e, kRight = 0xb5971bf1;

// Rows from top to bottom. flag: On and Off, nullptr is the split time.
struct SetupRow {
    const char* button;
    const char* data;
    bool GameOptions::* flag;
};
constexpr SetupRow kRows[] = {
    {"GaugesName", "GaugesData", &GameOptions::hud_gauges},        // 0x7588c6, 0x4d6a30
    {"PositionName", "PositionData", &GameOptions::hud_position},  // 0x7588c8, 0x4d6a70
    {"LapInfoName", "LapInfoData", &GameOptions::hud_lap_info},    // 0x7588ca, 0x4d6ab0
    {"SplitTimeName", "SplitTimeData", nullptr},                   // 0x7588d4, 0x4d6af0
    {"ScoreName", "ScoreData", &GameOptions::hud_score},           // 0x7588cc, 0x4d6b40
};
constexpr int kRowCount = int(sizeof(kRows) / sizeof(kRows[0]));

void show(PackagePlayer& player, const LanguageTable& language, const GameOptions& options) {
    for (const SetupRow& row : kRows) {
        const uint32_t label = !row.flag ? split_time_label(options.split_time) : options.*(row.flag) ? kOn : kOff;
        set_named_text(player, row.data, language_text(language, label, u""));
    }
}

}  // namespace

uint32_t split_time_label(SplitTimeMode mode) {
    switch (mode) {
        case SplitTimeMode::RaceLeader:
            return 0x6aee5cca;
        case SplitTimeMode::LapRecord:
            return 0x0988aa9e;
        case SplitTimeMode::BestLap:
            return 0x5d645acd;
        case SplitTimeMode::LastLap:
            return 0x640db893;
        case SplitTimeMode::Off:
            break;
    }
    return kOff;
}

SplitTimeMode step_split_time(SplitTimeMode mode, int step) {
    constexpr int kCount = int(SplitTimeMode::Off) + 1;
    return SplitTimeMode(((int(mode) + step) % kCount + kCount) % kCount);
}

void HudSetupScreen::open(PackagePlayer& player, const LanguageTable& language, const GameOptions& options) {
    row_ = 0;
    set_named_text(player, "Title", language_text(language, kTitle, u""));
    show(player, language, options);
    select(0, player);
}

// The buttons hand their light on to bar, caption and value, as in the other lists of the options.
void HudSetupScreen::select(int row, PackagePlayer& player) {
    if (row_ != row) forward_message(player, find_named(player, kRows[row_].button), message::Unhighlight);
    row_ = row;
    const int button = find_named(player, kRows[row].button);
    player.set_focus(button);
    forward_message(player, button, message::Highlight);
}

bool HudSetupScreen::press(MenuKey key, PackagePlayer& player, const LanguageTable& language, GameOptions& options) {
    if (key == MenuKey::Up || key == MenuKey::Down) {
        select((row_ + (key == MenuKey::Up ? kRowCount - 1 : 1)) % kRowCount, player);
        return false;
    }
    if (key != MenuKey::Left && key != MenuKey::Right) return false;
    const SetupRow& row = kRows[row_];
    forward_message(player, find_named(player, row.button), key == MenuKey::Left ? kLeft : kRight);
    if (row.flag)
        options.*(row.flag) = !(options.*(row.flag));
    else  // Left goes forward here (0x4d6af0), in the pause menu it goes back (0x4bff40)
        options.split_time = step_split_time(options.split_time, key == MenuKey::Left ? 1 : -1);
    show(player, language, options);
    return true;
}

std::optional<MenuKey> HudSetupScreen::point(const MenuMouse& mouse, PackagePlayer& player) {
    for (int i = 0; i < kRowCount; ++i) {
        const std::string n = std::to_string(i + 1);
        const bool left = mouse.in_rect(player, "arrow_L_button_option" + n);
        const bool right = mouse.in_rect(player, "arrow_R_button_option" + n);
        if (!left && !right && !mouse.over(player, kRows[i].button)) continue;
        if (i != row_) select(i, player);
        if (!mouse.clicked() || (!left && !right)) return std::nullopt;
        return left ? MenuKey::Left : MenuKey::Right;
    }
    return std::nullopt;
}

}  // namespace nfsu::frontend
