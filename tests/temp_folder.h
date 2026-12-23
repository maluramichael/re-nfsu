#pragma once
// Leerer Ordner unter %TEMP% (macOS: $TMPDIR) für Fälle, die Dateien schreiben. Räumt beim Anlegen und am Ende auf,
// damit der Fall wiederholbar ist (Leck-Build: jeder Fall läuft zweimal). Nur Dateien, keine Unterordner.
#ifdef _WIN32
#include "platform/os.h"
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <string>

#include "core/file.h"

namespace nfsu::test {

class TempFolder {
public:
    explicit TempFolder(const std::string& name) {
#ifdef _WIN32
        char dir[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, dir);
        path_ = path_join(dir, name + "_" + std::to_string(GetCurrentProcessId()));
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
