#pragma once
// A folder that check_game_folder accepts, without game data.
#include <filesystem>
#include <fstream>
#include <string>

#include "config/game_folder.h"
#include "core/file.h"
#include "temp_folder.h"

namespace nfsu::test {

inline void fill_game_copy(const std::string& dir) {
    for (const char* rel : required_game_files()) {
        const std::filesystem::path path = system_path(path_join(dir, rel));
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << "x";
    }
}

}  // namespace nfsu::test
