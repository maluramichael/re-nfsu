// Prüfung und Suche des Spielordners (engine/config/game_folder.h), gemeinsam für Launcher und Setup.
#include <filesystem>
#include <fstream>
#include <string>

#include "check.h"
#include "config/game_folder.h"
#include "core/file.h"
#include "platform/os.h"
#include "temp_folder.h"
#include "validation/inventory.h"

namespace nfsu::test {
namespace {

// A game folder that passes the check: every needed file with one letter, made by the standard library.
void write_required(const std::string& root) {
    for (const char* rel : required_game_files()) {
        const std::filesystem::path path = system_path(path_join(root, rel));
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << "x";
    }
}

}  // namespace

NFSU_TEST(game_folder_required_files) {
    const TempFolder folder("nfsu_test_game_folder");
    const std::string root = folder.file("game");
    make_directory(root);

    check(!check_game_folder("").ok && check_game_folder("").missing.empty(), "leerer Pfad ist kein Spielordner");
    check(!check_game_folder(root).ok && check_game_folder(root).missing == required_game_files().front(),
          "leerer Ordner: erste Pflichtdatei wird genannt");
    write_required(root);
    check(check_game_folder(root).ok && check_game_folder(path_join(root, "")).ok,
          "alle Pflichtdateien: gefunden, auch mit Trenner am Ende");
    write_text_file(path_join(root, required_game_files().back()), "");
    check(!check_game_folder(root).ok && check_game_folder(root).missing == required_game_files().back(),
          "leere Pflichtdatei zählt als fehlend");
    write_text_file(path_join(root, required_game_files().back()), "x");

    check(pick_game_folder({"", "Z:\\gibt\\es\\nicht", root}) == root, "der erste vollständige Kandidat gewinnt");
    check(pick_game_folder({"", "Z:\\gibt\\es\\nicht"}) == "Z:\\gibt\\es\\nicht", "sonst der erste nicht leere");
    check(pick_game_folder({"", ""}).empty(), "ohne Kandidaten leer");
    std::filesystem::remove_all(system_path(root));
}

#ifdef _WIN32
NFSU_TEST(game_folder_registry) {
    const char* const key = "Software\\re-nfsu-test-registry";
    constexpr DWORD kLongLength = 3 * MAX_PATH;  // an uninstall command in a deep folder is longer than MAX_PATH
    const std::string long_value(kLongLength, 'x');
    HKEY k;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        const char value[] = "C:\\Games\\NFS Underground\\";
        RegSetValueExA(k, "Install Dir", 0, REG_SZ, reinterpret_cast<const BYTE*>(value), sizeof(value));
        RegSetValueExA(k, "Long", 0, REG_SZ, reinterpret_cast<const BYTE*>(long_value.c_str()), kLongLength + 1);
        RegCloseKey(k);
    }
    check(read_registry_string(HKEY_CURRENT_USER, key, "Install Dir") == "C:\\Games\\NFS Underground\\",
          "Registry-Wert gelesen");
    check(read_registry_string(HKEY_CURRENT_USER, key, "Long") == long_value,
          "a value longer than MAX_PATH is read whole");
    check(read_registry_string(HKEY_CURRENT_USER, key, "fehlt").empty(), "fehlender Wert ist leer");
    RegDeleteKeyA(HKEY_CURRENT_USER, key);
}
#endif

NFSU_TEST(report_folder_names_game_folder) {
    const TempFolder root("nfsu_test_folder_names");
    const std::string game = root.file(kForeignName);
    write_required(game);
    const GameFolderCheck found = check_game_folder(game);
    check(found.ok, "the game is found, missing: " + found.missing);
    std::filesystem::remove_all(system_path(game));

#ifdef _WIN32
    const char* const key = "Software\\re-nfsu-test-folder-names";
    const std::wstring value = system_path(game).wstring();
    HKEY k = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(k, L"GameDir", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       DWORD(value.size() + 1) * DWORD(sizeof(wchar_t)));
        RegCloseKey(k);
    }
    const std::string read = read_registry_string(HKEY_CURRENT_USER, key, "GameDir");
    check(read == game, "the folder in the registry: " + read);
    RegDeleteKeyA(HKEY_CURRENT_USER, key);
#endif
}

NFSU_TEST_DATA(game_folder_real_installation) {
    const GameFolderCheck c = check_game_folder(game_dir);
    check(c.ok, "echte Installation besteht die Prüfung" + (c.ok ? std::string() : " (fehlt " + c.missing + ")"));
    // Die Pflichtliste nennt die Stadtdatei der Standardstrecke fest; hier nach der Größe aus TRACKB1001 gegengeprüft.
    const std::string stream = validation::to_lower(validation::resolve_track(game_dir, "1001").stream);
    check(stream.size() > 14 && stream.compare(stream.size() - 14, 14, "streaml1ra.bun") == 0,
          "Strecke 1001 liegt in STREAML1RA.BUN: " + stream);
}

}  // namespace nfsu::test
