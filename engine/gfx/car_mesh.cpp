#include "gfx/car_mesh.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "gfx/texture_cache.h"

namespace nfsu {
namespace {

// 36-Byte-Vertex: float3 Position, float3 Normale, D3DCOLOR, float2 UV (Caliko06 car_assets.md Abschnitt 3).
// Die Vertexfarbe nutzt car.efx nicht; hier ebenso (Materialfarbe statt Vertexfarbe).
constexpr DWORD kFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr uint32_t kStride = 36;

template <typename T>
void upload(T* buffer, const void* data, size_t bytes) {
    void* p = nullptr;
    if (FAILED(buffer->Lock(0, 0, &p, 0))) throw std::runtime_error("Puffer nicht sperrbar");
    std::memcpy(p, data, bytes);
    buffer->Unlock();
}

D3DCOLORVALUE color(Vec3 v, float a = 1) { return {v.x, v.y, v.z, a}; }

DWORD to_argb(Vec3 v) {
    auto c = [](float f) { return static_cast<DWORD>(std::min(std::max(f, 0.0f), 1.0f) * 255.0f + 0.5f); };
    return D3DCOLOR_ARGB(255, c(v.x), c(v.y), c(v.z));
}

}  // namespace

bool CarMesh::supports(const Solid& s) {
    return s.vertex_stride == kStride && s.vertex_count > 0 && !s.indices.empty();
}

CarMesh::CarMesh(IDirect3DDevice9* device, const Solid& solid) : vertex_count_(solid.vertex_count), groups_(solid.groups) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": kein Auto-Vertexformat (36 Byte)");
    const UINT vb_bytes = static_cast<UINT>(solid.vertices.size());
    if (FAILED(device->CreateVertexBuffer(vb_bytes, D3DUSAGE_WRITEONLY, kFvf, D3DPOOL_MANAGED, vertices_.put(), nullptr)))
        throw std::runtime_error(solid.name + ": Vertexpuffer nicht anlegbar");
    upload(vertices_.get(), solid.vertices.data(), vb_bytes);
    const UINT ib_bytes = static_cast<UINT>(solid.indices.size() * 2);
    if (FAILED(device->CreateIndexBuffer(ib_bytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, indices_.put(),
                                         nullptr)))
        throw std::runtime_error(solid.name + ": Indexpuffer nicht anlegbar");
    upload(indices_.get(), solid.indices.data(), ib_bytes);
}

void CarMesh::draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world,
                   const std::vector<SurfaceLook>& looks, bool translucent_pass) const {
    if (looks.size() != groups_.size()) throw std::logic_error("CarMesh::draw: je Gruppe genau ein SurfaceLook");
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&world));
    device->SetFVF(kFvf);
    device->SetStreamSource(0, vertices_.get(), 0, kStride);
    device->SetIndices(indices_.get());
    for (size_t i = 0; i < groups_.size(); ++i) {
        const SurfaceLook& look = looks[i];
        if (look.translucent != translucent_pass) continue;
        D3DMATERIAL9 m = {};
        m.Diffuse = color(look.diffuse, look.alpha);
        m.Ambient = color(look.ambient);
        m.Specular = color(look.specular);
        m.Power = look.specular_power;
        device->SetMaterial(&m);
        device->SetRenderState(D3DRS_TEXTUREFACTOR, to_argb(look.reflection));
        device->SetRenderState(D3DRS_ALPHATESTENABLE, look.alpha_test ? TRUE : FALSE);
        device->SetTexture(0, textures.find(look.texture));
        const MeshGroup& g = groups_[i];
        device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
    }
}

void begin_car_pass(IDirect3DDevice9* device, bool translucent_pass) {
    device->SetRenderState(D3DRS_LIGHTING, TRUE);
    device->SetRenderState(D3DRS_SPECULARENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_MATERIAL);
    device->SetRenderState(D3DRS_AMBIENTMATERIALSOURCE, D3DMCS_MATERIAL);
    device->SetRenderState(D3DRS_SPECULARMATERIALSOURCE, D3DMCS_MATERIAL);
    // Stufe 0: Textur * Licht, Alpha = Texturalpha * Materialalpha.
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    // Stufe 1: + Texturalpha * Spiegelungsersatz (car.efx: Texturalpha ist die Reflexionsmaske).
    device->SetTexture(1, nullptr);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATEALPHA_ADDCOLOR);
    device->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
    device->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TFACTOR);
    device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
    device->SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    // Durchsichtige Gruppen wie RenderQueue_BindMaterial 0x40f3d0: Alphablending an, Tiefe nicht schreiben.
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, translucent_pass ? TRUE : FALSE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetRenderState(D3DRS_ZWRITEENABLE, translucent_pass ? FALSE : TRUE);
}

void end_car_pass(IDirect3DDevice9* device) {
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    D3DMATERIAL9 white = {};
    white.Diffuse = {1, 1, 1, 1};
    white.Ambient = {1, 1, 1, 1};
    device->SetMaterial(&white);
}

}  // namespace nfsu
