#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

// Vertex strides in bytes of the supported Solid formats.
namespace solid_stride {
inline constexpr uint32_t kWorld = 24;    // float3 position, D3DCOLOR, float2 uv
inline constexpr uint32_t kCar = 36;      // float3 position, float3 normal, D3DCOLOR, float2 uv
inline constexpr uint32_t kSkinned = 60;  // car layout plus float3 weights and float3 bone indices
}  // namespace solid_stride

// Eine Zeichengruppe eines Meshes: Dreiecksliste mit einer Textur.
struct MeshGroup {
    uint32_t start_index = 0;
    uint32_t index_count = 0;
    uint8_t texture_slot = 0;         // Index in Solid::texture_hashes
    uint8_t material_slot = 0xff;     // Index in Solid::material_hashes, 0xff = keins
    uint32_t flags = 0;               // Bit 0: immer zeichnen (sonst Sichtprüfung)
    std::array<uint8_t, 16> bones{};  // only 60 byte vertices: their bone indices count in this list
};

// Ein zeichenbares Modell (Chunk 0x80134010).
// Quelle: Caliko06 docs/re/car_assets.md Abschnitte 1 und 3, docs/re/assets.md Zeilen 0x134011..0x134b03.
struct Solid {
    std::string name;
    uint32_t hash = 0;
    uint32_t mesh_flags = 0;
    uint32_t vertex_count = 0;
    uint32_t vertex_stride = 0;  // Autos 36 Byte: float3 Position, float3 Normale, D3DCOLOR, float2 UV
    std::vector<uint8_t> vertices;
    std::vector<uint16_t> indices;
    std::vector<MeshGroup> groups;
    std::vector<uint32_t> texture_hashes;
    std::vector<uint32_t> material_hashes;
};

// Liest alle Solids einer Datei (GEOMETRY.BIN, Streckenteile).
std::vector<Solid> load_solids(const ChunkFile& file);

}  // namespace nfsu
