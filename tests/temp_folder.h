#pragma once
// Leerer Ordner unter %TEMP% (macOS: $TMPDIR) für Fälle, die Dateien schreiben. Räumt beim Anlegen und am Ende auf,
// damit der Fall wiederholbar ist (Leck-Build: jeder Fall läuft zweimal). Nur Dateien, keine Unterordner.
#ifdef _WIN32
#include "platform/os.h"
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <fstream>
#include <sstream>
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

    void write(const std::string& name, const std::string& text) const {
        std::ofstream f(native_path(file(name)), std::ios::binary | std::ios::trunc);
        f << text;
    }
    std::string read(const std::string& name) const {
        std::ifstream f(native_path(file(name)), std::ios::binary);
        std::ostringstream text;
        text << f.rdbuf();
        return text.str();
    }

private:
    void clear() const {
        for (const DirEntry& e : list_directory(path_))
            if (!e.is_dir) remove_file(path_join(path_, e.name));
#ifdef _WIN32
        RemoveDirectoryA(path_.c_str());
#else
        ::rmdir(path_.c_str());
#endif
    }

    std::string path_;
};

}  // namespace nfsu::test
