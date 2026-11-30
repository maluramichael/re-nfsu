#pragma once
#include <d3d9.h>

#include <vector>

#include "assets/solid.h"
#include "core/math.h"
#include "gfx/com_ptr.h"

namespace nfsu {

class TextureCache;

// Ein Solid auf der GPU: Vertex- und Indexpuffer plus Zeichengruppen.
class Model {
public:
    Model(IDirect3DDevice9* device, const Solid& solid);

    void draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const;

private:
    ComPtr<IDirect3DVertexBuffer9> vertices_;
    ComPtr<IDirect3DIndexBuffer9> indices_;
    uint32_t vertex_count_ = 0;
    uint32_t stride_ = 0;
    std::vector<MeshGroup> groups_;
    std::vector<uint32_t> texture_hashes_;
};

// Zustände für Modelle mit fester Pipeline: ein gerichtetes Licht, Texturfarbe mal Licht.
void setup_fixed_function(IDirect3DDevice9* device);

}  // namespace nfsu
