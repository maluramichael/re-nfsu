#include "gfx/model.h"

#include <cstring>
#include <stdexcept>

#include "gfx/texture_cache.h"

namespace nfsu {
namespace {
// Caliko06 car_assets.md Abschnitt 3 (36 Byte) und census/car_draw_census.txt (Welt, Stride 24).
constexpr DWORD kCarFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr DWORD kWorldFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr uint32_t kCarStride = 36;
constexpr uint32_t kWorldStride = 24;

template <typename T>
void upload(T* buffer, const void* data, size_t bytes) {
    void* p = nullptr;
    if (FAILED(buffer->Lock(0, 0, &p, 0))) throw std::runtime_error("Puffer nicht sperrbar");
    std::memcpy(p, data, bytes);
    buffer->Unlock();
}
}  // namespace

bool Model::supports(const Solid& s) {
    return (s.vertex_stride == kCarStride || s.vertex_stride == kWorldStride) && s.vertex_count > 0 &&
           !s.indices.empty();
}

Model::Model(IDirect3DDevice9* device, const Solid& solid)
    : vertex_count_(solid.vertex_count),
      stride_(solid.vertex_stride),
      groups_(solid.groups),
      texture_hashes_(solid.texture_hashes) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": Vertexformat nicht unterstützt");
    lit_ = stride_ == kCarStride;
    fvf_ = lit_ ? kCarFvf : kWorldFvf;

    const UINT vb_bytes = static_cast<UINT>(solid.vertices.size());
    if (FAILED(device->CreateVertexBuffer(vb_bytes, D3DUSAGE_WRITEONLY, fvf_, D3DPOOL_MANAGED, vertices_.put(),
                                          nullptr)))
        throw std::runtime_error(solid.name + ": Vertexpuffer nicht anlegbar");
    upload(vertices_.get(), solid.vertices.data(), vb_bytes);

    const UINT ib_bytes = static_cast<UINT>(solid.indices.size() * 2);
    if (FAILED(device->CreateIndexBuffer(ib_bytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED,
                                         indices_.put(), nullptr)))
        throw std::runtime_error(solid.name + ": Indexpuffer nicht anlegbar");
    upload(indices_.get(), solid.indices.data(), ib_bytes);
}

void Model::draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const {
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&world));
    device->SetRenderState(D3DRS_LIGHTING, lit_ ? TRUE : FALSE);
    // Stadt: Texturalpha schneidet aus (Zäune, Bäume). Auto: Alpha ist Reflexionsmaske (car_assets.md).
    device->SetRenderState(D3DRS_ALPHATESTENABLE, lit_ ? FALSE : TRUE);
    // Gebackenes Licht der Stadt ist auf 0x7f als "normal hell" ausgelegt, daher doppelt modulieren.
    device->SetTextureStageState(0, D3DTSS_COLOROP, lit_ ? D3DTOP_MODULATE : D3DTOP_MODULATE2X);
    device->SetFVF(fvf_);
    device->SetStreamSource(0, vertices_.get(), 0, stride_);
    device->SetIndices(indices_.get());
    for (const MeshGroup& g : groups_) {
        const uint32_t hash = g.texture_slot < texture_hashes_.size() ? texture_hashes_[g.texture_slot] : 0;
        device->SetTexture(0, textures.find(hash));
        device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
    }
}

void setup_fixed_function(IDirect3DDevice9* device) {
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);  // Wicklung der Spieldaten noch nicht geprüft
    device->SetRenderState(D3DRS_AMBIENT, D3DCOLOR_XRGB(90, 90, 100));
    device->SetRenderState(D3DRS_NORMALIZENORMALS, TRUE);
    device->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_MATERIAL);
    device->SetRenderState(D3DRS_AMBIENTMATERIALSOURCE, D3DMCS_MATERIAL);
    device->SetRenderState(D3DRS_ALPHAREF, 0x40);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);

    D3DMATERIAL9 mat = {};
    mat.Diffuse = {1, 1, 1, 1};
    mat.Ambient = {1, 1, 1, 1};
    device->SetMaterial(&mat);

    D3DLIGHT9 light = {};
    light.Type = D3DLIGHT_DIRECTIONAL;
    light.Diffuse = {1, 1, 0.95f, 1};
    light.Direction = {-0.4f, -0.3f, -0.85f};
    device->SetLight(0, &light);
    device->LightEnable(0, TRUE);

    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    for (D3DSAMPLERSTATETYPE s : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER})
        device->SetSamplerState(0, s, D3DTEXF_LINEAR);
}

}  // namespace nfsu
