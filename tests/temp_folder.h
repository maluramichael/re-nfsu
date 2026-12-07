#pragma once
// Leerer Ordner unter %TEMP% für Fälle, die Dateien schreiben. Räumt beim Anlegen und am Ende auf, damit der Fall
// wiederholbar ist (Leck-Build: jeder Fall läuft zweimal). Nur Dateien, keine Unterordner.
#include <windows.h>

#include <fstream>
#include <sstream>
#include <string>

#include "core/file.h"

namespace nfsu::test {

class TempFolder {
public:
    explicit TempFolder(const std::string& name) {
        char dir[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, dir);
        path_ = path_join(dir, name + "_" + std::to_string(GetCurrentProcessId()));
        clear();
        CreateDirectoryA(path_.c_str(), nullptr);
    }
    ~TempFolder() { clear(); }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    const std::string& path() const { return path_; }
    std::string file(const std::string& name) const { return path_join(path_, name); }

    void write(const std::string& name, const std::string& text) const {
        std::ofstream f(file(name), std::ios::binary | std::ios::trunc);
        f << text;
    }
    std::string read(const std::string& name) const {
        std::ifstream f(file(name), std::ios::binary);
        std::ostringstream text;
        text << f.rdbuf();
        return text.str();
    }

private:
    void clear() const {
        WIN32_FIND_DATAA found;
        const HANDLE h = FindFirstFileA(path_join(path_, "*").c_str(), &found);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                DeleteFileA(path_join(path_, found.cFileName).c_str());
            } while (FindNextFileA(h, &found));
            FindClose(h);
        }
        RemoveDirectoryA(path_.c_str());
    }

    std::string path_;
};

}  // namespace nfsu::test
