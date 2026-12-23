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

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <utility>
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

// Converts backslashes to slashes, collapses repeated separators, and resolves existing components
// case-insensitively (ASCII letters only) on file systems that do not do so themselves. "." and ".." stay in path
// order so the OS resolves them after symlinks and checks missing or non-directory components itself. The trailing
// slash is preserved.
ResolvedPath resolve_path(const std::string& input) {
    std::string path = input;
    for (char& c : path)
        if (c == '\\') c = '/';

    const bool absolute = !path.empty() && path[0] == '/';
    const bool trailing_slash = !path.empty() && path.back() == '/';

    std::vector<std::string> parts;
    bool normalized = true;
    size_t at = 0;
    while (at < path.size()) {
        if (path[at] == '/') {
            if (at > 0 && path[at - 1] == '/') normalized = false;
            ++at;
            continue;
        }
        size_t next = path.find('/', at);
        if (next == std::string::npos) next = path.size();
        std::string part = path.substr(at, next - at);
        at = next;
        if (part == "." || part == "..") {
            normalized = false;
            parts.push_back(std::move(part));
            continue;
        }
        parts.push_back(std::move(part));
    }

    ResolvedPath result;
    if (normalized) {
        struct stat st;
        if (::stat(path.c_str(), &st) == 0) {
            result.path = path;
            result.exists = true;
            result.st = st;
            return result;
        }
    }

    std::string resolved = absolute ? "/" : "";
    bool missing = false;
    for (const std::string& part : parts) {
        if (part == "." || part == "..") {
            resolved = join_part(resolved, part);
            continue;
        }
        if (missing) {
            resolved = join_part(resolved, part);
            continue;
        }
        const std::string candidate = join_part(resolved, part);
        struct stat st;
        if (::stat(candidate.c_str(), &st) == 0) {
            resolved = candidate;
            continue;
        }
        const std::string match = find_ci(resolved, part);
        if (match.empty()) {
            missing = true;
            resolved = join_part(resolved, part);
        } else {
            resolved = join_part(resolved, match);
        }
    }

    if (resolved.empty() && !absolute && !path.empty()) resolved = ".";
    if (trailing_slash && !resolved.empty() && resolved.back() != '/') resolved += '/';

    result.path = resolved;
    struct stat st;
    if (!resolved.empty() && ::stat(resolved.c_str(), &st) == 0) {
        result.exists = true;
        result.st = st;
    }
    return result;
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
    std::FILE* in = std::fopen(native_path(from).c_str(), "rb");
    if (!in) return false;
    FileWriter out(to);
    if (!out.is_open()) {
        std::fclose(in);
        return false;
    }
    char buf[64 * 1024];
    bool ok = true;
    for (;;) {
        const size_t n = std::fread(buf, 1, sizeof(buf), in);
        if (n > 0 && !out.write(buf, n)) {
            ok = false;
            break;
        }
        if (n < sizeof(buf)) {
            if (std::ferror(in)) ok = false;
            break;
        }
    }
    std::fclose(in);
    return ok && out.close();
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
