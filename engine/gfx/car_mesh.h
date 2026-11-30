#pragma once
#include <d3d9.h>

#include <vector>

#include "assets/solid.h"
#include "core/math.h"
#include "gfx/com_ptr.h"
#include "gfx/surface_look.h"

namespace nfsu {

class TextureCache;

// Ein Auto-Solid auf der GPU (36-Byte-Vertex). Anders als gfx/Model bekommt jede Zeichengruppe ein eigenes
// Aussehen (Textur nach Umleitung, Material, Durchsichtigkeit), das der Aufrufer festlegt.
class CarMesh {
public:
    CarMesh(IDirect3DDevice9* device, const Solid& solid);

    static bool supports(const Solid& solid);
    size_t group_count() const { return groups_.size(); }

    // Zeichnet die Gruppen, deren looks[i].translucent == translucent_pass ist. looks hat je Gruppe einen Eintrag.
    void draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world,
              const std::vector<SurfaceLook>& looks, bool translucent_pass) const;

private:
    ComPtr<IDirect3DVertexBuffer9> vertices_;
    ComPtr<IDirect3DIndexBuffer9> indices_;
    uint32_t vertex_count_ = 0;
    std::vector<MeshGroup> groups_;
};

// Zustände für Autos setzen (vor dem ersten CarMesh::draw eines Durchgangs) und danach zurücksetzen,
// damit gfx/Model und die Stadt unverändert weiterzeichnen.
void begin_car_pass(IDirect3DDevice9* device, bool translucent_pass);
void end_car_pass(IDirect3DDevice9* device);

}  // namespace nfsu
