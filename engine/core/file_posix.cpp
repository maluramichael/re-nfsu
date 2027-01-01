// Large file support for 32-bit POSIX builds: fseeko/ftello use 64-bit offsets.
#if !defined(__APPLE__) && !defined(_FILE_OFFSET_BITS)
#define _FILE_OFFSET_BITS 64
#endif

// POSIX-Teil von core/file.h (macOS, Linux): Dateisystem über stat, opendir, rename. Gegenstück: file_win32.cpp.
// Aufbau nach re-silver engine/core/file_posix.cpp (#3825).
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/file.h"
#include "core/file_internal.h"

namespace nfsu {
namespace {

// ASCII-only case folding: deterministic and independent of the C locale. Game asset names are ASCII.
char ascii_lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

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
        if (*pattern != '?' && ascii_lower(*pattern) != ascii_lower(*name)) return false;
        ++name;
    }
    return !*name;
}

bool equals_ci(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return false;
    return true;
}

// Directory entry in dir matching name regardless of case. Empty if none matches. If several entries differ only
// in case, the lexicographically smallest one wins so the result is deterministic.
std::string find_ci(const std::string& dir, const std::string& name) {
    DIR* d = ::opendir(dir.empty() ? "." : dir.c_str());
    if (!d) return {};
    std::string found;
    bool have = false;
    while (const dirent* e = ::readdir(d)) {
        if (!equals_ci(name, e->d_name)) continue;
        if (!have || found.compare(e->d_name) > 0) {
            found = e->d_name;
            have = true;
        }
    }
    ::closedir(d);
    return found;
}

std::string join_part(const std::string& base, const std::string& part) {
    if (base.empty()) return part;
    if (base.back() == '/') return base + part;
    return base + "/" + part;
}

struct ResolvedPath {
    std::string path;
    bool exists = false;
    struct stat st = {};
};

ResolvedPath stat_path(const std::string& path) {
    ResolvedPath result;
    result.path = path;
    result.exists = !path.empty() && ::stat(path.c_str(), &result.st) == 0;
    return result;
}

bool is_dots(const std::string& part) {
    return part == "." || part == "..";
}

// The components between the slashes. clean: no doubled separator, no "." and no "..".
std::vector<std::string> split_path(const std::string& path, bool& clean) {
    std::vector<std::string> parts;
    clean = path.find("//") == std::string::npos;
    size_t at = 0;
    while (at < path.size()) {
        const size_t next = std::min(path.find('/', at), path.size());
        if (next > at) {
            parts.push_back(path.substr(at, next - at));
            if (is_dots(parts.back())) clean = false;
        }
        at = next + 1;
    }
    return parts;
}

// Appends the components to root, each as it is on disk. From the first missing one on they stay as given.
std::string resolve_parts(const std::string& root, const std::vector<std::string>& parts) {
    std::string resolved = root;
    bool missing = false;
    for (const std::string& part : parts) {
        const std::string candidate = join_part(resolved, part);
        if (missing || is_dots(part) || stat_path(candidate).exists) {
            resolved = candidate;
            continue;
        }
        const std::string match = find_ci(resolved, part);
        missing = match.empty();
        resolved = missing ? candidate : join_part(resolved, match);
    }
    return resolved;
}

// Converts backslashes to slashes, collapses repeated separators, and resolves existing components
// case-insensitively (ASCII letters only) on file systems that do not do so themselves. "." and ".." stay in path
// order so the OS resolves them after symlinks and checks missing or non-directory components itself. The trailing
// slash is preserved.
ResolvedPath resolve_path(const std::string& input) {
    std::string path = input;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (path.empty()) return {};

    bool clean = false;
    const std::vector<std::string> parts = split_path(path, clean);
    if (clean) {
        const ResolvedPath as_given = stat_path(path);
        if (as_given.exists) return as_given;
    }
    std::string resolved = resolve_parts(path.front() == '/' ? "/" : "", parts);
    if (path.back() == '/' && resolved.back() != '/') resolved += '/';
    return stat_path(resolved);
}

}  // namespace

std::string native_path(const std::string& path) {
    return resolve_path(path).path;
}

bool file_exists(const std::string& path) {
    const ResolvedPath resolved = resolve_path(path);
    return resolved.exists && S_ISREG(resolved.st.st_mode);
}

bool file_size(const std::string& path, uint64_t& size) {
    const ResolvedPath resolved = resolve_path(path);
    if (!resolved.exists || !S_ISREG(resolved.st.st_mode)) return false;
    size = uint64_t(resolved.st.st_size);
    return true;
}

std::vector<DirEntry> list_directory(const std::string& dir, const std::string& pattern) {
    std::vector<DirEntry> out;
    const std::string base = native_path(dir);
    DIR* d = ::opendir(base.c_str());
    if (!d) return out;
    while (const dirent* e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == ".." || !wildcard_match(pattern.c_str(), n.c_str())) continue;
        struct stat st;
        if (::stat(path_join(base, n).c_str(), &st) != 0) continue;
        DirEntry entry;
        entry.name = n;
        entry.is_dir = S_ISDIR(st.st_mode);
        entry.size = entry.is_dir ? 0 : uint64_t(st.st_size);
        out.push_back(entry);
    }
    ::closedir(d);
    return out;
}

std::vector<DirEntry> list_directory_utf8(const std::string& dir) {
    return list_directory(dir);
}

std::string utf8_argument(const std::string& argument) {
    return argument;
}

bool make_directory(const std::string& path) {
    return ::mkdir(native_path(path).c_str(), 0777) == 0 || errno == EEXIST;
}

bool remove_directory(const std::string& path) {
    return ::rmdir(native_path(path).c_str()) == 0;
}

bool remove_file(const std::string& path) {
    return ::unlink(native_path(path).c_str()) == 0;
}

bool copy_file(const std::string& from, const std::string& to, bool overwrite) {
    if (!overwrite && file_exists(to)) return false;
    const std::unique_ptr<std::FILE, int (*)(std::FILE*)> in(std::fopen(native_path(from).c_str(), "rb"), &std::fclose);
    if (!in) return false;
    FileWriter out(to);
    if (!out.is_open()) return false;
    std::vector<char> buffer(size_t{64} * 1024);
    while (!std::feof(in.get())) {
        const size_t n = std::fread(buffer.data(), 1, buffer.size(), in.get());
        if (std::ferror(in.get())) return false;
        if (n > 0 && !out.write(buffer.data(), n)) return false;
    }
    return out.close();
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
    std::string beside = exe_dir.substr(0, exe_dir.find_last_of('/', exe_dir.size() - tail.size()));
    if (file_exists(path_join(beside, "Global/GLOBALB.BUN"))) return beside;
    return path_join(home, "Games/nfsu");
}

std::string program_directory() {
    const char* home = std::getenv("HOME");
    return program_directory_for(exe_directory(), home ? home : "");
}

namespace detail {

std::FILE* open_stream(const std::string& path, StreamMode mode) {
    return std::fopen(native_path(path).c_str(), mode == StreamMode::Read ? "rb" : "wb");
}

bool seek_file(std::FILE* file, uint64_t offset, SeekOrigin origin) {
    if (offset > static_cast<uint64_t>(std::numeric_limits<off_t>::max())) return false;
    const int whence = origin == SeekOrigin::Begin ? SEEK_SET : SEEK_END;
    return ::fseeko(file, static_cast<off_t>(offset), whence) == 0;
}

std::optional<uint64_t> tell_file(std::FILE* file) {
    const off_t pos = ::ftello(file);
    if (pos < 0) return std::nullopt;
    return static_cast<uint64_t>(pos);
}

}  // namespace detail

}  // namespace nfsu
