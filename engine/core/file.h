#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu {

// Liest eine ganze Datei. Wirft std::runtime_error mit Pfad, wenn das nicht geht.
std::vector<uint8_t> read_file(const std::string& path);

bool file_exists(const std::string& path);

// Eintrag eines Verzeichnisses (ohne "." und "..").
struct DirEntry {
    std::string name;
    bool is_dir = false;
    uint64_t size = 0;
};
// Einträge von dir, deren Name zum Muster passt ("*" und "?" wie bei FindFirstFile; ohne Muster alle).
std::vector<DirEntry> list_directory(const std::string& dir, const std::string& pattern = "*");
// Dateigröße, false wenn es die Datei nicht gibt oder es ein Verzeichnis ist.
bool file_size(const std::string& path, uint64_t& size);
// Legt das Verzeichnis an (ein Ebene). true auch, wenn es schon da ist.
bool make_directory(const std::string& path);
bool remove_file(const std::string& path);
// Kopiert eine Datei. overwrite false: schlägt fehl, wenn das Ziel schon existiert.
bool copy_file(const std::string& from, const std::string& to, bool overwrite);
// Benennt um und ersetzt dabei ein vorhandenes Ziel (Schreiben über eine .tmp-Datei).
bool replace_file(const std::string& from, const std::string& to);

// Pfad in der Schreibweise des Systems. Die Datenpfade im Code und in den Spieldateien nutzen Backslashes
// ("Global\\GLOBALB.BUN"): unter Windows bleibt der Pfad, sonst werden daraus Schrägstriche. Alle Funktionen dieser
// Datei rufen es selbst auf; wer Pfade sonst öffnet (fopen, ifstream), ruft es vorher.
std::string native_path(const std::string& path);

// Verbindet zwei Pfadteile mit genau einem Trenner (Backslash unter Windows, sonst Schrägstrich).
std::string path_join(const std::string& a, const std::string& b);

// Verzeichnis der laufenden Exe (ohne abschließenden Trenner).
std::string exe_directory();

// Folder for settings, saves and the log, also the default for the game data. It is the folder of the program, except
// inside a macOS app: writing into the bundle would break its signature and an update would delete the saves. There it
// is the folder that contains the .app if the game lies in it, otherwise ~/Games/nfsu.
std::string program_directory();
#ifndef _WIN32
// The rule behind it, for the test.
std::string program_directory_for(const std::string& exe_dir, const std::string& home);
#endif

}  // namespace nfsu
