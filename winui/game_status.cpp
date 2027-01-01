#include "winui/game_status.h"

#include "config/game_folder.h"
#include "core/wide_text_win32.h"

namespace nfsu::winui {

bool describe_game_folder(const std::wstring& dir, std::wstring& message) {
    if (dir.empty()) {
        message = L"Choose the folder where Need for Speed Underground is installed.";
        return false;
    }
    const GameFolderCheck c = check_game_folder(utf8_from_wide(dir));
    message =
        c.ok ? std::wstring(L"Need for Speed Underground found.") : wide_from_utf8(game_folder_problem(c.missing));
    return c.ok;
}

}  // namespace nfsu::winui
