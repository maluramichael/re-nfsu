#include "assets/solid.h"

#include <cstring>
#include <stdexcept>

#include "assets/chunk_ids.h"

namespace nfsu {
namespace {

constexpr size_t kGroupSize = 0x3c;

// Hash-Tabellen (Textur 0x134012, Material 0x134013): Paare (u32 Hash, u32 Laufzeitzeiger).
// Die Anzahl steht im Solid-Kopf; vor den Paaren kann Füllung liegen, deshalb vom Ende lesen.
std::vector<uint32_t> read_hash_table(ByteView p, size_t count) {
    if (count * 8 > p.size) throw std::runtime_error("Hash-Tabelle kürzer als angegeben");
    std::vector<uint32_t> out;
    out.reserve(count);
    const size_t start = p.size - count * 8;
    for (size_t i = 0; i < count; ++i) out.push_back(p.read<uint32_t>(start + i * 8));
    return out;
}

void read_mesh(const ChunkFile& file, const Chunk& mesh, Solid& s) {
    using namespace chunk_id;
    const ByteView bytes = file.bytes();
    ByteView vertices, groups, indices;
    for (const Chunk& c : file.children(mesh.payload)) {
        switch (c.id) {
            case MeshHeader: {
                // Kopf 64 Byte, 16-Byte-ausgerichtet: +0xc Flags, +0x10 Gruppen, +0x34 Vertexzahl.
                ByteView h = c.aligned_payload(bytes, 0x10);
                s.mesh_flags = h.read<uint32_t>(0x0c);
                s.vertex_count = h.read<uint32_t>(0x34);
                break;
            }
            case MeshVertices:
                vertices = c.aligned_payload(bytes, 0x80);
                break;
            case MeshGroups:
                groups = c.aligned_payload(bytes, 0x10);
                break;
            case MeshIndices:
                indices = c.aligned_payload(bytes, 0x10);
                break;
            default:
                break;
        }
    }
    // 57 Meshes in STREAML1RA haben keine Vertices (Platzhalter, z. B. "__DELETEME").
    if (s.vertex_count == 0) return;
    if (vertices.size % s.vertex_count != 0)
        throw std::runtime_error(s.name + ": Vertexdaten passen nicht zur Vertexzahl");
    s.vertex_stride = static_cast<uint32_t>(vertices.size / s.vertex_count);
    s.vertices.assign(vertices.begin(), vertices.end());

    s.indices.resize(indices.size / 2);
    if (!s.indices.empty()) std::memcpy(s.indices.data(), indices.data, s.indices.size() * 2);

    // Gruppe 0x3c Byte: +0xc Indexzahl, +0x1c Texturslot, +0x20 Materialslot, +0x34 Startindex, +0x38 Flags.
    // Aufruf im Spiel: DrawIndexedPrimitive(TRIANGLELIST, 0, 0, Vertexzahl, Start, Anzahl / 3).
    for (size_t k = 0; k + kGroupSize <= groups.size; k += kGroupSize) {
        ByteView g = groups.sub(k, kGroupSize);
        MeshGroup mg;
        mg.index_count = g.read<uint32_t>(0x0c);
        mg.texture_slot = g.read<uint8_t>(0x1c);
        mg.material_slot = g.read<uint8_t>(0x20);
        mg.start_index = g.read<uint32_t>(0x34);
        mg.flags = g.read<uint32_t>(0x38);
        if (s.vertex_stride == solid_stride::kSkinned)  // +0x21, BonePalette_Load 0x4102f0
            for (size_t i = 0; i < mg.bones.size(); ++i) mg.bones[i] = g.read<uint8_t>(0x21 + i);
        if (mg.start_index + mg.index_count > s.indices.size())
            throw std::runtime_error(s.name + ": Gruppe liegt außerhalb der Indexdaten");
        s.groups.push_back(mg);
    }
}

Solid read_solid(const ChunkFile& file, const Chunk& solid) {
    using namespace chunk_id;
    nfsu::Solid s;
    size_t texture_count = 0, material_count = 0;
    for (const Chunk& c : file.children(solid.payload)) {
        switch (c.id) {
            case SolidHeader: {
                // 16-Byte-ausgerichtet (davor 0x11-Füllung, in STREAML1RA häufig, in GEOMETRY.BIN selten).
                // +0x10 Namens-Hash, +0x19 Texturzahl, +0x1a Materialzahl, Name ab +0x94.
                const ByteView h = c.aligned_payload(file.bytes(), 0x10);
                s.hash = h.read<uint32_t>(0x10);
                texture_count = h.read<uint8_t>(0x19);
                material_count = h.read<uint8_t>(0x1a);
                s.name = h.read_string(0x94, h.size - 0x94);
                break;
            }
            case SolidTextures:
                s.texture_hashes = read_hash_table(c.payload, texture_count);
                break;
            case SolidMaterials:
                s.material_hashes = read_hash_table(c.payload, material_count);
                break;
            case SolidMesh:
                read_mesh(file, c, s);
                break;
            default:
                break;
        }
    }
    return s;
}

}  // namespace

std::vector<Solid> load_solids(const ChunkFile& file) {
    std::vector<Solid> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id == chunk_id::Solid) out.push_back(read_solid(file, c));
    });
    return out;
}

}  // namespace nfsu
