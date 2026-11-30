#pragma once
#include <d3d9.h>

#include <vector>

#include "assets/solid.h"
#include "core/math.h"
#include "gfx/com_ptr.h"

namespace nfsu {

class TextureCache;

// Ein Solid auf der GPU: Vertex- und Indexpuffer plus Zeichengruppen.
// Zwei Vertexformate der Spieldaten:
//   36 Byte (Autos):  Position, Normale, Farbe, UV, beleuchtet über die Normale;
//   24 Byte (Stadt):  Position, Farbe, UV, Licht ist in die Vertexfarbe gebacken.
class Model {
public:
    Model(IDirect3DDevice9* device, const Solid& solid);

    static bool supports(const Solid& solid);
    void draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const;

private:
    ComPtr<IDirect3DVertexBuffer9> vertices_;
    ComPtr<IDirect3DIndexBuffer9> indices_;
    DWORD fvf_ = 0;
    bool lit_ = false;
    uint32_t vertex_count_ = 0;
    uint32_t stride_ = 0;
    std::vector<MeshGroup> groups_;
    std::vector<uint32_t> texture_hashes_;
};

// Gemeinsame Zustände der festen Pipeline: Tiefe, Licht, Texturfilter.
void setup_fixed_function(IDirect3DDevice9* device);

}  // namespace nfsu
