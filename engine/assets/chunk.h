#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace nfsu {

// Alle BUN/BIN/LZC-Dateien sind flache Chunk-Listen: u32 id, u32 Größe, Nutzdaten.
// Bit 31 der id markiert einen Container aus weiteren Chunks, id 0 ist Füllung.
// Quelle: Caliko06 docs/re/assets.md "Answer", tools/re/chunks.py.
struct Chunk {
    uint32_t id = 0;
    size_t offset = 0;  // Dateioffset des Chunk-Kopfs
    ByteView payload;   // Nutzdaten ohne Kopf

    bool is_container() const { return (id & 0x80000000u) != 0; }
    size_t payload_offset() const { return offset + 8; }

    // Viele Chunks beginnen ihre Daten erst an einer ausgerichteten Dateiposition
    // (davor 0x11-Füllbytes). Ausrichtung bezieht sich auf den Dateianfang.
    ByteView aligned_payload(const ByteView& file, size_t alignment) const;
};

// Eine geladene Chunk-Datei. Besitzt die (bei .lzc entpackten) Bytes.
class ChunkFile {
public:
    static ChunkFile load(const std::string& path);
    static ChunkFile from_bytes(std::vector<uint8_t> bytes, std::string name);

    const std::string& name() const { return name_; }
    ByteView bytes() const { return {data_.data(), data_.size()}; }

    // Direkte Kinder eines Bereichs (Datei oder Container-Nutzdaten).
    std::vector<Chunk> children(ByteView range) const;
    std::vector<Chunk> top_level() const { return children(bytes()); }

    // Alle Chunks in Dateireihenfolge (Tiefensuche), mit Tiefe.
    void walk(const std::function<void(const Chunk&, int depth)>& visit) const;

private:
    void walk_range(ByteView range, int depth, const std::function<void(const Chunk&, int)>& visit) const;

    std::string name_;
    std::vector<uint8_t> data_;
};

}  // namespace nfsu
