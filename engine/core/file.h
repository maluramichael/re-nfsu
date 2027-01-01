#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Every path and file name here is UTF-8, on Windows too. Text that Windows hands over is converted where it comes in.
namespace nfsu {

// Liest eine ganze Datei. Wirft std::runtime_error mit Pfad, wenn das nicht geht.
std::vector<uint8_t> read_file(const std::string& path);

// Reads size bytes starting at offset. Throws std::runtime_error with the path if the file or range cannot be read.
std::vector<uint8_t> read_file_range(const std::string& path, uint64_t offset, size_t size);

// Reads a whole file as text. Returns std::nullopt if the file cannot be read.
std::optional<std::string> read_text_file(const std::string& path);

// Writes a whole file, replacing any existing content. Returns false on failure.
bool write_file(const std::string& path, const void* data, size_t size);
bool write_text_file(const std::string& path, const std::string& text);
// Writes a 24 bit BMP of a picture with 4 bytes per pixel (B, G, R, unused), first row on top.
bool write_bmp(const std::string& path, uint32_t width, uint32_t height, const std::vector<uint8_t>& bgra);

// Binary output file, truncated on open and closed in the destructor. Movable, not copyable.
class FileWriter {
public:
    FileWriter() = default;
    explicit FileWriter(const std::string& path);

    bool is_open() const { return file_ != nullptr; }
    bool write(const void* data, size_t size);
    bool flush();
    bool close();

private:
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> file_{nullptr, &std::fclose};
};

bool file_exists(const std::string& path);

// Eintrag eines Verzeichnisses (ohne "." und "..").
struct DirEntry {
    std::string name;
    bool is_dir = false;
    uint64_t size = 0;
};
// Einträge von dir, deren Name zum Muster passt ("*" und "?" wie bei FindFirstFile; ohne Muster alle).
std::vector<DirEntry> list_directory(const std::string& dir, const std::string& pattern = "*");
// The same as list_directory without a pattern.
std::vector<DirEntry> list_directory_utf8(const std::string& dir);
// Text of argv or std::getenv in UTF-8 (Windows hands it over in its code page). Characters outside the code page are
// lost by then: the programs take their command line from re::command_line.
std::string utf8_argument(const std::string& argument);
// Dateigröße, false wenn es die Datei nicht gibt oder es ein Verzeichnis ist.
bool file_size(const std::string& path, uint64_t& size);
// Legt das Verzeichnis an (ein Ebene). true auch, wenn es schon da ist.
bool make_directory(const std::string& path);
// Removes an empty directory. Returns false if it does not exist or is not empty.
bool remove_directory(const std::string& path);
bool remove_file(const std::string& path);
// Kopiert eine Datei. overwrite false: schlägt fehl, wenn das Ziel schon existiert.
bool copy_file(const std::string& from, const std::string& to, bool overwrite);
// Benennt um und ersetzt dabei ein vorhandenes Ziel (Schreiben über eine .tmp-Datei).
bool replace_file(const std::string& from, const std::string& to);

// Path in the system's spelling. Data paths in code and game files use backslashes ("Global\\GLOBALB.BUN"):
// on Windows the path stays as is. Elsewhere backslashes become slashes, repeated separators collapse, and existing
// components are resolved case-insensitively for ASCII letters; "." and ".." stay in path order so the OS resolves
// them after symlinks and checks missing or non-directory components itself. All functions in this file call it
// internally; only low-level platform code such as mapped_file_posix.cpp needs it directly, application code uses
// the facade.
std::string native_path(const std::string& path);

// Verbindet zwei Pfadteile mit genau einem Trenner (Backslash unter Windows, sonst Schrägstrich).
std::string path_join(const std::string& a, const std::string& b);

// Verzeichnis der laufenden Exe (ohne abschließenden Trenner).
std::string exe_directory();

// Folder for settings, saves and the log, also the default for the game data. It is the folder of the program, except
// inside a macOS app: writing into the bundle would break its signature and an update would delete the saves. There it
// is the folder that contains the .app if the game lies in it, otherwise ~/Games/nfsu.
std::string program_directory();
// A file beside the program: settings, save games, the log.
inline std::string program_file(const std::string& name) {
    return path_join(program_directory(), name);
}
#ifndef _WIN32
// The rule behind it, for the test.
std::string program_directory_for(const std::string& exe_dir, const std::string& home);
#endif

}  // namespace nfsu
