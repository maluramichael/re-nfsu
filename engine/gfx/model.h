#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <memory>
#include "assets/solid.h"
#include "assets/texture_material.h"
#include "core/math.h"
#include "gfx/gfx_device.h"
#include "render/device.h"

namespace nfsu {

class TextureCache;

// Zeichenzustand je Textur-Hash (aus den Texturrecords, assets/texture_material.h).
class MaterialTable {
public:
    void add_all(const std::vector<TextureMaterial>& materials);
    // nullptr, wenn der Hash unbekannt ist (dann wie undurchsichtig ohne Alphatest).
    const TextureMaterial* find(uint32_t texture_hash) const;
    size_t size() const { return by_hash_.size(); }

private:
    std::unordered_map<uint32_t, TextureMaterial> by_hash_;
};

// Durchgang beim Zeichnen der Stadt: erst alles Undurchsichtige (auch Alphatest), dann alles Gemischte.
// Das Original zeichnet nach Effekt sortiert in Warteschlangenreihenfolge (RenderQueue_Flush 0x40ed70);
// gemischte Flächen schreiben dort keine Tiefe und können von später gezeichneten undurchsichtigen
// Flächen überdeckt werden. Der zweite Durchgang vermeidet das (bewusste Abweichung).
enum class WorldPass { Opaque, Blended };

// Ein Solid auf der GPU: Vertex- und Indexpuffer plus Zeichengruppen.
// Drei Vertexformate der Spieldaten (Länge = Vertexbytes / Vertexzahl):
//   36 Byte (Autos): float3 Position, float3 Normale, D3DCOLOR, float2 UV (car_assets.md Abschnitt 3).
//   24 Byte (Stadt): float3 Position, D3DCOLOR, float2 UV; Licht ist in die Vertexfarbe gebacken
//                    (world.efx VS_INPUT position, color, texcoord; census/car_draw_census.txt Stride 24).
//   60 Byte (Zuschauer, Fahnenmädchen; Mesh-Flags 0x4081, Bit 0x01 wählt worldbone.efx über die
//            Tabelle 0x701440): wie 36 Byte, dazu float3 Gewichte und float3 Knochenindizes
//            (worldbone.efx VS_INPUT position, normal, color, texcoord, blendweight, blendindices;
//            Gewichte 1/0/0 oder 0.5/0.5/0 in STREAML1RA). Bones: scene/city_figures.cpp.
// Packed: the geometry sits in the shared buffers of scene/world_pack.h.
enum class ModelBuffers : uint8_t { Own, Packed };

class Model {
public:
    Model(GfxDevice* device, const Solid& solid);
    // City packs all static geometry into shared buffers (scene/world_pack.h) and only keeps the
    // Model metadata; no per-model GPU buffers are created for ModelBuffers::Packed.
    Model(GfxDevice* device, const Solid& solid, ModelBuffers buffers);

    static bool supports(const Solid& solid);

    // Native frontend scene draw with explicit view/projection and the same material passes as the fixed pipeline.
    void draw(GfxDevice* device, const TextureCache& textures, const Mat4& world, const Mat4& view,
              const Mat4& projection, const MaterialTable* materials = nullptr, WorldPass pass = WorldPass::Opaque,
              bool depth_test = true, bool depth_write = true) const;

    // Windows-Stadt (scene/city.cpp zeichnet mit den Shadern aus gfx/world_shaders.h): Puffer binden, dann je
    // Gruppe draw_group. Vertexdeklaration und Shader setzt der Aufrufer. Auf macOS/Linux packt WorldPack die
    // Geometrie; diese Methoden setzen voraus, dass Puffer angelegt wurden (ModelBuffers::Own).
    void bind_buffers(GfxDevice* device) const;
    void draw_group(GfxDevice* device, const MeshGroup& g) const;
    const std::vector<MeshGroup>& groups() const { return groups_; }
    uint32_t group_texture(const MeshGroup& g) const;
    uint32_t group_material(const MeshGroup& g) const;  // 0 without one
    bool skinned() const { return stride_ == solid_stride::kSkinned; }

    uint32_t mesh_flags() const { return mesh_flags_; }
    uint32_t vertex_stride() const { return stride_; }
    const std::vector<uint32_t>& texture_hashes() const { return texture_hashes_; }

private:
    void merge_groups(const Solid& solid);
    void require_buffers() const;
    std::unique_ptr<render::Buffer> vertices_;
    std::unique_ptr<render::Buffer> indices_;
    bool lit_ = false;
    uint32_t mesh_flags_ = 0;
    uint32_t stride_ = 0;
    std::vector<MeshGroup> groups_;
    std::vector<uint32_t> texture_hashes_;
    std::vector<uint32_t> material_hashes_;
};

// Rechteck in der Welt, dem Auge zugewandt.
struct ProbeRect {
    Vec3 center;
    float half_width = 0, half_height = 0;
};

// Anteil des Rechtecks, vor dem laut Tiefenpuffer nichts liegt (0 bis 1; 1 ohne Occlusion-Query oder außerhalb des
// Bilds). Das Ergebnis ist das des vorigen Aufrufs, sonst müsste das Spiel auf die Grafikkarte warten. Farben,
// Tiefen und Zustände bleiben stehen.
float visible_share(GfxDevice* device, const Mat4& view, const Mat4& projection, const ProbeRect& rect);

}  // namespace nfsu
