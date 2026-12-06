#include "config/game_folder.h"

#include "core/file.h"

namespace nfsu {
namespace {

// Eintrag der Original-Installation. Als 32-Bit-Programm liest Windows ihn unter 64-Bit aus WOW6432Node.
const char* const kEaKey = "SOFTWARE\\EA GAMES\\Need For Speed Underground";
const char* const kEaValue = "Install Dir";

// Vorhanden und nicht leer: Teilkopien und abgebrochene Installationen hinterlassen leere Dateien.
bool has_content(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a)) return false;
    return !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (a.nFileSizeHigh != 0 || a.nFileSizeLow != 0);
}

}  // namespace

const std::vector<const char*>& required_game_files() {
    // Belegt an den Ladestellen ohne file_exists-Rückfall: frontend/front_end.cpp, frontend/front_end_flow.cpp,
    // hud/hud.cpp, game/race_simulation.cpp, scene/city.cpp, scene/car_model.cpp.
    static const std::vector<const char*> files = {
        "Global\\GLOBALB.BUN",
        "Global\\GLOBALA.BUN",
        "Global\\INGAMEB.BUN",
        "FrontEnd\\FrontB.lzc",
        "Languages\\English.bin",
        "Languages\\LanguageTextures.bin",
        "Tracks\\TRACKB1001.lzc",
        "Tracks\\STREAML1RA.BUN",
        "Cars\\RX7\\GEOMETRY.BIN",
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

std::string read_registry_string(HKEY root, const char* key, const char* value) {
    HKEY k;
    if (RegOpenKeyExA(root, key, 0, KEY_READ, &k) != ERROR_SUCCESS) return "";
    char buf[MAX_PATH + 1] = {};  // RegQueryValueExA ergänzt keine abschließende 0
    DWORD size = MAX_PATH, type = 0;
    const LONG r = RegQueryValueExA(k, value, nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(k);
    return r == ERROR_SUCCESS && type == REG_SZ ? std::string(buf) : std::string();
}

std::string pick_game_folder(const std::vector<std::string>& candidates) {
    for (const std::string& dir : candidates)
        if (check_game_folder(dir).ok) return dir;
    for (const std::string& dir : candidates)
        if (!dir.empty()) return dir;
    return "";
}

std::string find_game_folder(const std::string& first) {
    std::vector<std::string> candidates = {first,
                                           read_registry_string(HKEY_CURRENT_USER, kAppsKey, kAppsGameDirValue),
                                           read_registry_string(HKEY_LOCAL_MACHINE, kEaKey, kEaValue)};
    // Der Ordner der Exe zählt nur, wenn dort wirklich das Spiel liegt: sonst stünde der Programmordner im Feld.
    const std::string own = exe_directory();
    if (check_game_folder(own).ok) candidates.push_back(own);
    return pick_game_folder(candidates);
}

}  // namespace nfsu
