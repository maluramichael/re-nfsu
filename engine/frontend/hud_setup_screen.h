#pragma once
// OPTIONS, DISPLAY, Setup Player HUD on MU_OptionsHUD.fng ("HUD SETUP", Speed.exe 1.4: factory 0x4d6210, set-up
// 0x4d6270, messages 0x4d67b0): which gauges the race shows. The original only switches them on and off, it has no
// screen that moves them.
//   Up, Down     other row
//   Left, Right  changes the value
#include <optional>

#include "config/game_options.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/menu_key.h"
#include "frontend/menu_mouse.h"

namespace nfsu::frontend {

// Language text of a split time setting (jump table 0x4d69c0, the same texts as in the pause menu 0x4bfba8).
uint32_t split_time_label(SplitTimeMode mode);
// The next or the previous setting; both ends wrap.
SplitTimeMode step_split_time(SplitTimeMode mode, int step);

class HudSetupScreen {
public:
    static constexpr const char* kPackage = "MU_OptionsHUD.fng";

    void open(PackagePlayer& player, const LanguageTable& language, const GameOptions& options);
    // true: an option has changed. Back is not handled here.
    bool press(MenuKey key, PackagePlayer& player, const LanguageTable& language, GameOptions& options);
    // Mouse (0x4d6690): the row under the pointer is selected, a click on its arrows is Left or Right.
    std::optional<MenuKey> point(const MenuMouse& mouse, PackagePlayer& player);

private:
    void select(int row, PackagePlayer& player);

    int row_ = 0;
};

}  // namespace nfsu::frontend
