#include "config/game_folder.h"

#include <cstdlib>
#ifdef _WIN32
#include <cwchar>
#endif

#include "core/file.h"
#ifdef _WIN32
#include "core/wide_text_win32.h"
#endif

namespace nfsu {
namespace {

#ifdef _WIN32
// Eintrag der Original-Installation. Als 32-Bit-Programm liest Windows ihn unter 64-Bit aus WOW6432Node.
const char* const kEaKey = "SOFTWARE\\EA GAMES\\Need For Speed Underground";
const char* const kEaValue = "Install Dir";
#endif

// Vorhanden und nicht leer: Teilkopien und abgebrochene Installationen hinterlassen leere Dateien.
bool has_content(const std::string& path) {
    uint64_t size = 0;
    return file_size(path, size) && size != 0;
}

}  // namespace

const std::vector<const char*>& required_game_files() {
    // Belegt an den Ladestellen ohne file_exists-Rückfall: frontend/front_end.cpp, frontend/front_end_flow.cpp,
    // hud/hud.cpp, game/race_simulation.cpp, scene/city.cpp, scene/car_model.cpp.
    static const std::vector<const char*> files = {
        "Global\\GLOBALB.BUN",    "Global\\GLOBALA.BUN",    "Global\\INGAMEB.BUN",
        "FrontEnd\\FrontB.lzc",   "Languages\\English.bin", "Languages\\LanguageTextures.bin",
        "Tracks\\TRACKB1001.lzc", "Tracks\\STREAML1RA.BUN", "Cars\\RX7\\GEOMETRY.BIN",
    };
    return files;
}

GameFolderCheck check_game_folder(const std::string& dir) {
    GameFolderCheck c;
    if (dir.empty()) return c;
    for (const char* rel : required_game_files()) {
        if (!has_content(path_join(dir, rel))) {
            c.missing = rel;
            return c;
        }
    }
    c.ok = true;
    return c;
}

std::string game_folder_problem(const std::string& missing) {
    return "The game is not in this folder (" + missing +
           " is missing or empty). Choose the folder of your installed Need for Speed Underground.";
}

#ifdef _WIN32
std::string read_registry_string(HKEY root, const char* key, const char* value) {
    HKEY k;
    if (RegOpenKeyExW(root, wide_from_utf8(key).c_str(), 0, KEY_READ, &k) != ERROR_SUCCESS) return "";
    const std::wstring name = wide_from_utf8(value);
    // First the size: a path fits into MAX_PATH, a command line such as UninstallString may not.
    DWORD bytes = 0, type = 0;
    std::wstring text;
    LONG r = RegQueryValueExW(k, name.c_str(), nullptr, &type, nullptr, &bytes);
    if (r == ERROR_SUCCESS && type == REG_SZ) {
        text.resize((bytes + 1) / sizeof(wchar_t));
        r = RegQueryValueExW(k, name.c_str(), nullptr, &type, reinterpret_cast<BYTE*>(text.data()), &bytes);
    }
    RegCloseKey(k);
    if (r != ERROR_SUCCESS || type != REG_SZ) return "";
    text.resize(std::wcslen(text.c_str()));  // the stored value may or may not include the closing 0
    return utf8_from_wide(text);
}
#endif

std::string installed_language() {
#ifdef _WIN32
    // The original tries both keys (Speed.exe 1.4, 0x401160 to 0x401200).
    for (const char* key : {kEaKey, "SOFTWARE\\EA GAMES\\NFS Underground"}) {
        std::string value = read_registry_string(HKEY_LOCAL_MACHINE, key, "Language");
        if (!value.empty()) return value;
    }
#endif
    return "";
}

std::string pick_game_folder(const std::vector<std::string>& candidates) {
    for (const std::string& dir : candidates)
        if (check_game_folder(dir).ok) return dir;
    for (const std::string& dir : candidates)
        if (!dir.empty()) return dir;
    return "";
}

std::string find_game_folder(const std::string& first) {
#ifdef _WIN32
    std::vector<std::string> candidates = {first, read_registry_string(HKEY_CURRENT_USER, kAppsKey, kAppsGameDirValue),
                                           read_registry_string(HKEY_LOCAL_MACHINE, kEaKey, kEaValue)};
#else
    std::vector<std::string> candidates = {first};
    if (const char* home = std::getenv("HOME")) candidates.push_back(path_join(home, "Games/nfsu"));
#endif
    // Der Ordner der Exe zählt nur, wenn dort wirklich das Spiel liegt: sonst stünde der Programmordner im Feld.
    const std::string own = exe_directory();
    if (check_game_folder(own).ok) candidates.push_back(own);
    return pick_game_folder(candidates);
}

}  // namespace nfsu
