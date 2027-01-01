#pragma once
// Leerer Ordner unter %TEMP% (macOS: $TMPDIR) für Fälle, die Dateien schreiben. Räumt beim Anlegen und am Ende auf,
// damit der Fall wiederholbar ist (Leck-Build: jeder Fall läuft zweimal). Nur Dateien, keine Unterordner.
#ifdef _WIN32
#include "platform/os.h"
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <string>

#include "core/file.h"

namespace nfsu::test {

// A folder name in UTF-8 with an umlaut, a space and a Cyrillic letter: no ANSI code page of Windows has both letters.
constexpr const char* kForeignName = "Spiele \xc3\xbc \xd0\x96";

// For the standard library, which knows nothing of core/file.h: what a test creates with it has the name on disk.
inline std::filesystem::path system_path(const std::string& utf8) {
    return std::filesystem::u8path(native_path(utf8));
}

class TempFolder {
public:
    explicit TempFolder(const std::string& name) {
#ifdef _WIN32
        path_ = path_join(std::filesystem::temp_directory_path().u8string(),
                          name + "_" + std::to_string(GetCurrentProcessId()));
#else
        const char* tmp = std::getenv("TMPDIR");
        path_ = path_join(tmp && *tmp ? tmp : "/tmp", name + "_" + std::to_string(getpid()));
#endif
        clear();
        make_directory(path_);
    }
    ~TempFolder() { clear(); }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    const std::string& path() const { return path_; }
    std::string file(const std::string& name) const { return path_join(path_, name); }

    void write(const std::string& name, const std::string& text) const { write_text_file(file(name), text); }
    std::string read(const std::string& name) const { return read_text_file(file(name)).value_or(std::string()); }

private:
    void clear() const {
        for (const DirEntry& e : list_directory(path_))
            if (!e.is_dir) remove_file(path_join(path_, e.name));
        remove_directory(path_);
    }

    std::string path_;
};

}  // namespace nfsu::test
