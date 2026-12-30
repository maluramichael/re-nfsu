#pragma once
// Which sound a key makes on which screen (FEScreenSound, Speed.exe 1.4: 0x4cd180). The table of the original is in
// docs/module-audio.md, "Menu sounds".
#include <optional>
#include <string_view>

#include "frontend/menu_requests.h"

namespace nfsu::frontend {

// key: the sound of the key on most screens, from Up to Back. package: the original package of the screen. Empty where
// the key is silent.
std::optional<UiSound> screen_sound(UiSound key, std::string_view package);

// Opening the page of a performance part (0x50a2bc). path: as in UpgradeSpec::level, 0..8.
UiSound performance_sound(int path);

}  // namespace nfsu::frontend
