#include "core/file.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>

#include "core/file_internal.h"

namespace nfsu {
namespace {

std::wstring wide(const std::string& s, UINT code_page) {
    const int n = MultiByteToWideChar(code_page, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(code_page, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

std::string utf8(const std::wstring& s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

}  // namespace

std::string native_path(const std::string& path) {
    return path;
}

bool file_exists(const std::string& path) {
    DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool file_size(const std::string& path, uint64_t& size) {
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a)) return false;
    if (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return false;
    size = (uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    return true;
}

std::vector<DirEntry> list_directory(const std::string& dir, const std::string& pattern) {
    std::vector<DirEntry> out;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::string n = fd.cFileName;
        if (n == "." || n == "..") continue;
        DirEntry e;
        e.name = n;
        e.is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        e.size = (uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
        out.push_back(e);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return out;
}

std::vector<DirEntry> list_directory_utf8(const std::string& dir) {
    std::vector<DirEntry> out;
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileW(wide(path_join(dir, "*"), CP_UTF8).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::string name = utf8(fd.cFileName);
        if (name == "." || name == "..") continue;
        out.push_back({name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
                       (uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::string utf8_argument(const std::string& argument) {
    return utf8(wide(argument, CP_ACP));
}

bool make_directory(const std::string& path) {
    return CreateDirectoryA(path.c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool remove_directory(const std::string& path) {
    return RemoveDirectoryA(path.c_str()) != 0;
}

bool remove_file(const std::string& path) {
    return DeleteFileA(path.c_str()) != 0;
}

bool copy_file(const std::string& from, const std::string& to, bool overwrite) {
    return CopyFileA(from.c_str(), to.c_str(), overwrite ? FALSE : TRUE) != 0;
}

bool replace_file(const std::string& from, const std::string& to) {
    return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

std::string exe_directory() {
    char buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string p(buf, n);
    size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

std::string program_directory() {
    return exe_directory();
}

namespace detail {

// _fseeki64/_ftelli64 on XP only work with the statically linked runtime (/MT in CMakeLists.txt), not msvcrt.dll.
bool seek_file(std::FILE* file, uint64_t offset, SeekOrigin origin) {
    if (offset > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) return false;
    const int whence = origin == SeekOrigin::Begin ? SEEK_SET : SEEK_END;
    return ::_fseeki64(file, static_cast<int64_t>(offset), whence) == 0;
}

std::optional<uint64_t> tell_file(std::FILE* file) {
    const int64_t pos = ::_ftelli64(file);
    if (pos < 0) return std::nullopt;
    return static_cast<uint64_t>(pos);
}

}  // namespace detail

}  // namespace nfsu
