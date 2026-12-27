#pragma once
// The OPTIONS menu's settings of one player profile. The original keeps them in two files per profile (.opt, written by
// 0x41e200 and read by 0x41e330, and .cfg with the controls, 0x41c7a0 and 0x41c680); here it is one text file with the
// keys of nfsu.ini (config/game_options.h).
//
// nfsu.ini stays the default: a profile without a file starts with its values. The file also remembers those values
// ("ini.<key>"). What the player changed in the launcher since then differs from them and wins, so the launcher still
// works for every profile.
#include <string>

#include "config/game_options.h"

namespace nfsu {

struct ProfileOptions {
    GameOptions options;  // what the profile plays with
    GameOptions ini;      // nfsu.ini at that time
};

std::string format_profile_options(const ProfileOptions& p);
// ini: the values of nfsu.ini now, nullptr if this run does not know them (hidden runs). Keys the text lacks and
// invalid values leave the default.
ProfileOptions parse_profile_options(const std::string& text, const GameOptions* ini);

}  // namespace nfsu
