#include "winui/game_status.h"

#include "config/game_folder.h"
#include "winui/text.h"

namespace nfsu::winui {

bool describe_game_folder(const std::wstring& dir, std::string& ansi, std::wstring& message) {
    const bool representable = to_ansi(dir, ansi);
    if (!representable) ansi.clear();
    if (dir.empty()) {
        message = L"Choose the folder where Need for Speed Underground is installed.";
        return false;
    }
    if (!representable) {
        message = L"The folder name contains characters the engine cannot open.";
        return false;
    }
    const GameFolderCheck c = check_game_folder(ansi);
    message = c.ok ? std::wstring(L"Need for Speed Underground found.")
                   : L"The game is not in this folder (" + widen(c.missing) + L" is missing or empty).";
    return c.ok;
}

}  // namespace nfsu::winui
