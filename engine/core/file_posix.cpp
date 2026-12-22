// POSIX-Teil von core/file.h (macOS, Linux): Dateisystem über stat, opendir, rename. Gegenstück: file_win32.cpp.
// Aufbau nach re-silver engine/core/file_posix.cpp (#3825).
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "core/file.h"

namespace nfsu {
namespace {

// Muster mit * und ?, Groß und Kleinschreibung egal (wie FindFirstFile).
bool wildcard_match(const char* pattern, const char* name) {
    for (; *pattern; ++pattern) {
        if (*pattern == '*') {
            while (pattern[1] == '*') ++pattern;
            for (const char* n = name;; ++n) {
                if (wildcard_match(pattern + 1, n)) return true;
                if (!*n) return false;
            }
        }
        if (!*name) return false;
        if (*pattern != '?' &&
            std::tolower(static_cast<unsigned char>(*pattern)) != std::tolower(static_cast<unsigned char>(*name)))
            return false;
        ++name;
    }
    return !*name;
}

}  // namespace

std::string native_path(const std::string& path) {
    std::string out = path;
    for (char& c : out)
        if (c == '\\') c = '/';
    return out;
}

bool file_exists(const std::string& path) {
    struct stat st;
    return ::stat(native_path(path).c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool file_size(const std::string& path, uint64_t& size) {
    struct stat st;
    if (::stat(native_path(path).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
    size = uint64_t(st.st_size);
    return true;
}

std::vector<DirEntry> list_directory(const std::string& dir, const std::string& pattern) {
    std::vector<DirEntry> out;
    DIR* d = ::opendir(native_path(dir).c_str());
    if (!d) return out;
    while (const dirent* e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == ".." || !wildcard_match(pattern.c_str(), n.c_str())) continue;
        struct stat st;
        if (::stat(native_path(path_join(dir, n)).c_str(), &st) != 0) continue;
        DirEntry entry;
        entry.name = n;
        entry.is_dir = S_ISDIR(st.st_mode);
        entry.size = entry.is_dir ? 0 : uint64_t(st.st_size);
        out.push_back(entry);
    }
    ::closedir(d);
    return out;
}

bool make_directory(const std::string& path) {
    return ::mkdir(native_path(path).c_str(), 0777) == 0 || errno == EEXIST;
}

bool remove_file(const std::string& path) {
    return ::unlink(native_path(path).c_str()) == 0;
}

bool copy_file(const std::string& from, const std::string& to, bool overwrite) {
    if (!overwrite && file_exists(to)) return false;
    std::ifstream in(native_path(from), std::ios::binary);
    if (!in) return false;
    std::ofstream out(native_path(to), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << in.rdbuf();
    out.close();
    return static_cast<bool>(out);
}

bool replace_file(const std::string& from, const std::string& to) {
    return std::rename(native_path(from).c_str(), native_path(to).c_str()) == 0;
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (a.back() == '/' || a.back() == '\\') return a + b;
    return a + "/" + b;
}

std::string exe_directory() {
    char buf[PATH_MAX] = {};
#ifdef __APPLE__
    uint32_t n = sizeof(buf);
    if (_NSGetExecutablePath(buf, &n) != 0) return ".";
#else
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return ".";
    buf[n] = 0;
#endif
    const std::string p(buf);
    const size_t cut = p.find_last_of('/');
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

std::string program_directory_for(const std::string& exe_dir, const std::string& home) {
    const std::string tail = ".app/Contents/MacOS";
    if (exe_dir.size() <= tail.size() || exe_dir.compare(exe_dir.size() - tail.size(), tail.size(), tail) != 0)
        return exe_dir;
    const std::string beside = exe_dir.substr(0, exe_dir.find_last_of('/', exe_dir.size() - tail.size()));
    if (file_exists(path_join(beside, "Global/GLOBALB.BUN"))) return beside;
    return path_join(home, "Games/nfsu");
}

std::string program_directory() {
    const char* home = std::getenv("HOME");
    return program_directory_for(exe_directory(), home ? home : "");
}

}  // namespace nfsu
