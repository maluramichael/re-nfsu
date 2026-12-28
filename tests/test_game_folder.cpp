// Prüfung und Suche des Spielordners (engine/config/game_folder.h), gemeinsam für Launcher und Setup.
#include "platform/os.h"

#include <string>

#include "check.h"
#include "config/game_folder.h"
#include "core/file.h"
#include "validation/inventory.h"

namespace nfsu::test {
namespace {

void write_text(const std::string& path, const char* text) {
    write_text_file(path, text ? text : "");
}

// Legt die Ordner über der Datei an (zwei Ebenen unter root reichen für die Pflichtdateien).
void write_required(const std::string& root, const std::string& rel) {
    for (size_t cut = rel.find('\\'); cut != std::string::npos; cut = rel.find('\\', cut + 1))
        CreateDirectoryA(path_join(root, rel.substr(0, cut)).c_str(), nullptr);
    write_text(path_join(root, rel), "x");
}

void remove_tree(const std::string& root) {
    for (const char* rel : required_game_files()) {
        std::string p = path_join(root, rel);
        DeleteFileA(p.c_str());
        for (size_t cut = p.find_last_of('\\'); cut > root.size(); cut = p.find_last_of('\\')) {
            p.erase(cut);
            RemoveDirectoryA(p.c_str());  // scheitert, solange noch etwas drin liegt
        }
    }
    RemoveDirectoryA(root.c_str());
}

}  // namespace

NFSU_TEST(game_folder_required_files) {
    char temp[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, temp);
    const std::string root = path_join(temp, "nfsu_test_game_folder");
    remove_tree(root);
    CreateDirectoryA(root.c_str(), nullptr);

    check(!check_game_folder("").ok && check_game_folder("").missing.empty(), "leerer Pfad ist kein Spielordner");
    check(!check_game_folder(root).ok && check_game_folder(root).missing == required_game_files().front(),
          "leerer Ordner: erste Pflichtdatei wird genannt");
    for (const char* rel : required_game_files()) write_required(root, rel);
    check(check_game_folder(root).ok && check_game_folder(root + "\\").ok,
          "alle Pflichtdateien: gefunden, auch mit Backslash");
    write_text(path_join(root, required_game_files().back()), "");
    check(!check_game_folder(root).ok && check_game_folder(root).missing == required_game_files().back(),
          "leere Pflichtdatei zählt als fehlend");
    write_text(path_join(root, required_game_files().back()), "x");

    check(pick_game_folder({"", "Z:\\gibt\\es\\nicht", root}) == root, "der erste vollständige Kandidat gewinnt");
    check(pick_game_folder({"", "Z:\\gibt\\es\\nicht"}) == "Z:\\gibt\\es\\nicht", "sonst der erste nicht leere");
    check(pick_game_folder({"", ""}).empty(), "ohne Kandidaten leer");
    remove_tree(root);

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

NFSU_TEST_DATA(game_folder_real_installation) {
    const GameFolderCheck c = check_game_folder(game_dir);
    check(c.ok, "echte Installation besteht die Prüfung" + (c.ok ? std::string() : " (fehlt " + c.missing + ")"));
    // Die Pflichtliste nennt die Stadtdatei der Standardstrecke fest; hier nach der Größe aus TRACKB1001 gegengeprüft.
    const std::string stream = validation::to_lower(validation::resolve_track(game_dir, "1001").stream);
    check(stream.size() > 14 && stream.compare(stream.size() - 14, 14, "streaml1ra.bun") == 0,
          "Strecke 1001 liegt in STREAML1RA.BUN: " + stream);
}

}  // namespace nfsu::test
