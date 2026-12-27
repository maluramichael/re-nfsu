#include "assets/chunk.h"

#include <stdexcept>

#include "assets/jdlz.h"
#include "core/file.h"

namespace nfsu {
namespace {

// The files of the game nest at most 4 deep. Without a limit a broken file ends the stack.
constexpr int kMaxDepth = 32;

}  // namespace

ByteView Chunk::aligned_payload(const ByteView& file, size_t alignment) const {
    const size_t start = align_up(payload_offset(), alignment);
    const size_t end = payload_offset() + payload.size;
    if (start >= end) return {};
    return file.sub(start, end - start);
}

ChunkFile ChunkFile::load(const std::string& path) {
    std::vector<uint8_t> raw = read_file(path);
    ByteView view(raw.data(), raw.size());
    if (is_jdlz(view)) raw = jdlz_decompress(view);
    return from_bytes(std::move(raw), path);
}

ChunkFile ChunkFile::from_bytes(std::vector<uint8_t> bytes, std::string name) {
    ChunkFile f;
    f.data_ = std::move(bytes);
    f.name_ = std::move(name);
    return f;
}

std::vector<Chunk> ChunkFile::children(ByteView range) const {
    const ByteView file = bytes();
    if (range.data < file.data || range.data + range.size > file.data + file.size)
        throw std::out_of_range("Chunk-Bereich liegt nicht in der Datei");
    std::vector<Chunk> out;
    size_t pos = 0;
    while (pos + 8 <= range.size) {
        const uint32_t id = range.read<uint32_t>(pos);
        const uint32_t size = range.read<uint32_t>(pos + 4);
        if (size > range.size - pos - 8) throw std::runtime_error(name_ + ": Chunk ragt über seinen Container hinaus");
        Chunk c;
        c.id = id;
        c.offset = static_cast<size_t>(range.data - file.data) + pos;
        c.payload = range.sub(pos + 8, size);
        out.push_back(c);
        pos += 8 + size;
    }
    if (pos != range.size) throw std::runtime_error(name_ + ": Chunks füllen ihren Container nicht genau");
    return out;
}

void ChunkFile::walk(const std::function<void(const Chunk&, int)>& visit) const {
    walk_range(bytes(), 0, visit);
}

void ChunkFile::walk_range(ByteView range, int depth, const std::function<void(const Chunk&, int)>& visit) const {
    if (depth > kMaxDepth) throw std::runtime_error(name_ + ": chunks nested too deep");
    for (const Chunk& c : children(range)) {
        visit(c, depth);
        if (c.is_container()) walk_range(c.payload, depth + 1, visit);
    }
}

}  // namespace nfsu
