#include "validation/inventory.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

#include "core/file.h"

namespace nfsu::validation {
namespace {

// StreamSectionInfo, siehe inventory.h.
constexpr uint32_t kStreamSectionInfo = 0x00034108;

struct DirEntry {
    std::string name;
    bool is_dir = false;
    uint64_t size = 0;
};

// Einträge eines Verzeichnisses passend zu pattern (FindFirstFile-Muster, ohne "." und "..").
std::vector<DirEntry> list_dir(const std::string& dir, const std::string& pattern = "*") {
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

bool has_chunk_extension(const std::string& name) {
    const std::string l = to_lower(name);
    for (const char* ext : {".bun", ".bin", ".lzc"}) {
        const size_t n = std::char_traits<char>::length(ext);
        if (l.size() > n && l.compare(l.size() - n, n, ext) == 0) return true;
    }
    return false;
}

void collect(const std::string& root, const std::string& rel, std::vector<std::string>& out) {
    for (const DirEntry& e : list_dir(rel.empty() ? root : path_join(root, rel))) {
        const std::string child = rel.empty() ? e.name : rel + "/" + e.name;
        if (e.is_dir)
            collect(root, child, out);
        else if (has_chunk_extension(e.name))
            out.push_back(child);
    }
}

void sort_paths(std::vector<std::string>& v) {
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): Verschieben innerhalb von std::sort
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return to_lower(a) < to_lower(b); });
}

}  // namespace

std::string to_lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

Shard parse_shard(const std::string& text) {
    const size_t slash = text.find('/');
    if (slash == std::string::npos) throw std::runtime_error("--shard erwartet i/n, bekommen: " + text);
    Shard s;
    s.index = std::atoi(text.substr(0, slash).c_str());
    s.count = std::atoi(text.substr(slash + 1).c_str());
    if (s.count < 1 || s.index < 0 || s.index >= s.count)
        throw std::runtime_error("--shard i/n braucht 0 <= i < n, bekommen: " + text);
    return s;
}

std::vector<std::string> find_chunk_files(const std::string& game_dir) {
    std::vector<std::string> out;
    collect(game_dir, "", out);
    sort_paths(out);
    return out;
}

std::vector<std::string> find_cars(const std::string& game_dir) {
    std::vector<std::string> out;
    const std::string cars = path_join(game_dir, "Cars");
    for (const DirEntry& e : list_dir(cars))
        if (e.is_dir && file_exists(path_join(path_join(cars, e.name), "GEOMETRY.BIN"))) out.push_back(e.name);
    sort_paths(out);
    return out;
}

std::vector<std::string> find_tracks(const std::string& game_dir) {
    std::vector<std::string> out;
    for (const DirEntry& e : list_dir(path_join(game_dir, "Tracks"), "TRACKB*.lzc")) {
        const std::string l = to_lower(e.name);
        if (l.size() != std::string("trackb0000.lzc").size() || l.compare(l.size() - 4, 4, ".lzc") != 0) continue;
        out.push_back(e.name.substr(6, l.size() - 6 - 4));
    }
    sort_paths(out);
    return out;
}

std::vector<std::string> listed_but_missing(const std::string& game_dir) {
    std::vector<std::string> out;
    const std::string list = path_join(game_dir, "filelist.txt");
    if (!file_exists(list)) return out;
    const std::vector<uint8_t> bytes = read_file(list);
    std::string line;
    auto finish = [&] {
        // Zeilen "1,1,Tracks\STREAML1RA.BUN": drittes Feld ist der Pfad relativ zur Installation.
        const size_t c1 = line.find(','), c2 = c1 == std::string::npos ? c1 : line.find(',', c1 + 1);
        if (c2 != std::string::npos) {
            std::string rel = line.substr(c2 + 1);
            while (!rel.empty() && (rel.back() == ' ' || rel.back() == '\r')) rel.pop_back();
            std::replace(rel.begin(), rel.end(), '\\', '/');
            if (rel.find('*') == std::string::npos && has_chunk_extension(rel) &&
                !file_exists(path_join(game_dir, rel)))
                out.push_back(rel);
        }
        line.clear();
    };
    for (uint8_t b : bytes) {
        if (b == '\n')
            finish();
        else
            line += char(b);
    }
    finish();
    sort_paths(out);
    return out;
}

bool is_part_library(const std::string& car) {
    const std::string l = to_lower(car);
    return l == "wheels" || l == "brakes" || l == "exhaust" || l == "plates";
}

uint32_t stream_size_from_trackb(const ChunkFile& trackb) {
    uint32_t size = 0;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id == kStreamSectionInfo && c.payload.size >= 8) size = c.payload.read<uint32_t>(4);
    });
    return size;
}

TrackFiles resolve_track(const std::string& game_dir, const std::string& id) {
    const std::string tracks = path_join(game_dir, "Tracks");
    TrackFiles t;
    t.id = id;
    t.trackb = path_join(tracks, "TRACKB" + id + ".lzc");
    t.stream_size = stream_size_from_trackb(ChunkFile::load(t.trackb));

    // Basisdateien heißen STREAM<region>.BUN (ohne '_'), Streckenteile STREAM<region>_<id>.BUN.
    for (const DirEntry& e : list_dir(tracks, "STREAM*.BUN")) {
        if (e.is_dir) continue;
        const std::string l = to_lower(e.name);
        if (l.find('_') == std::string::npos && t.stream_size != 0 && e.size == t.stream_size)
            t.stream = path_join(tracks, e.name);
        const std::string suffix = "_" + to_lower(id) + ".bun";
        if (l.size() > suffix.size() && l.compare(l.size() - suffix.size(), suffix.size(), suffix) == 0 && e.size > 0)
            t.stream_overlay = path_join(tracks, e.name);
    }
    const std::string tex = path_join(tracks, "TEX" + id + "TRACK.BIN");
    if (file_exists(tex)) t.textures = tex;
    return t;
}

}  // namespace nfsu::validation
