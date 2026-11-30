#include "gfx/model.h"

#include <cstring>
#include <stdexcept>

#include "gfx/texture_cache.h"

namespace nfsu {
namespace {
constexpr DWORD kCarFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr DWORD kWorldFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr uint32_t kCarStride = 36;
constexpr uint32_t kWorldStride = 24;
constexpr uint32_t kSkinnedStride = 60;

// RenderQueue_BindMaterial 0x40f43c: mov esi, 0xaa als ALPHAREF, wenn Texturrecord +0x55 == 1.
constexpr DWORD kWorldAlphaRef = 0xaa;

// Erste 36 Byte des 60-Byte-Formats wie beim Auto; Gewichte (+36) und Indizes (+48) bleiben ungenutzt.
const D3DVERTEXELEMENT9 kSkinnedElements[] = {
    {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
    {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0},
    {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
    {0, 28, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
    D3DDECL_END()};

template <typename T>
void upload(T* buffer, const void* data, size_t bytes) {
    void* p = nullptr;
    if (FAILED(buffer->Lock(0, 0, &p, 0))) throw std::runtime_error("Puffer nicht sperrbar");
    std::memcpy(p, data, bytes);
    buffer->Unlock();
}
}  // namespace

void MaterialTable::add_all(const std::vector<TextureMaterial>& materials) {
    for (const TextureMaterial& m : materials) by_hash_[m.hash] = m;
}

const TextureMaterial* MaterialTable::find(uint32_t texture_hash) const {
    auto it = by_hash_.find(texture_hash);
    return it != by_hash_.end() ? &it->second : nullptr;
}

bool Model::supports(const Solid& s) {
    return (s.vertex_stride == kCarStride || s.vertex_stride == kWorldStride || s.vertex_stride == kSkinnedStride) &&
           s.vertex_count > 0 && !s.indices.empty();
}

Model::Model(IDirect3DDevice9* device, const Solid& solid)
    : mesh_flags_(solid.mesh_flags),
      vertex_count_(solid.vertex_count),
      stride_(solid.vertex_stride),
      groups_(solid.groups),
      texture_hashes_(solid.texture_hashes) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": Vertexformat nicht unterstützt");
    lit_ = stride_ != kWorldStride;
    if (stride_ == kSkinnedStride) {
        if (FAILED(device->CreateVertexDeclaration(kSkinnedElements, declaration_.put())))
            throw std::runtime_error(solid.name + ": Vertexdeklaration nicht anlegbar");
    } else {
        fvf_ = lit_ ? kCarFvf : kWorldFvf;
    }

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

uint32_t Model::group_texture(const MeshGroup& g) const {
    return g.texture_slot < texture_hashes_.size() ? texture_hashes_[g.texture_slot] : 0;
}

void Model::bind(IDirect3DDevice9* device, const Mat4& world) const {
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&world));
    device->SetRenderState(D3DRS_LIGHTING, lit_ ? TRUE : FALSE);
    if (declaration_)
        device->SetVertexDeclaration(declaration_.get());
    else
        device->SetFVF(fvf_);
    device->SetStreamSource(0, vertices_.get(), 0, stride_);
    device->SetIndices(indices_.get());
}

void Model::draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const {
    bind(device, world);
    // Auto: Alpha ist Reflexionsmaske (car_assets.md), kein Ausschneiden.
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetTextureStageState(0, D3DTSS_COLOROP, lit_ ? D3DTOP_MODULATE : D3DTOP_MODULATE2X);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    for (const MeshGroup& g : groups_) {
        device->SetTexture(0, textures.find(group_texture(g)));
        device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
    }
}

void Model::draw_world(IDirect3DDevice9* device, const TextureCache& textures, const MaterialTable& materials,
                       const Mat4& world, WorldPass pass) const {
    bool bound = false;
    for (const MeshGroup& g : groups_) {
        const uint32_t hash = group_texture(g);
        const TextureMaterial* m = materials.find(hash);
        const TextureBlend blend = m ? m->blend : TextureBlend::None;
        if ((blend != TextureBlend::None) != (pass == WorldPass::Blended)) continue;
        if (!bound) {
            bind(device, world);
            // world.efx world_fixed: ColorOp und AlphaOp Modulate2x (Textur, Vertexfarbe).
            // Zuschauer (worldbone.efx) werden im Original per Kugelflächenfunktionen beleuchtet,
            // hier mit dem festen Licht wie die Autos (Annahme, gleicher Eindruck).
            device->SetTextureStageState(0, D3DTSS_COLOROP, lit_ ? D3DTOP_MODULATE : D3DTOP_MODULATE2X);
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, lit_ ? D3DTOP_SELECTARG1 : D3DTOP_MODULATE2X);
            device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
            bound = true;
        }
        device->SetRenderState(D3DRS_ALPHATESTENABLE, m && m->alpha_test ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ALPHAREF, kWorldAlphaRef);
        if (pass == WorldPass::Blended) {
            // 0x40f4ab..0x40f4cc: SrcBlend 5 (SRCALPHA), DestBlend 6 (INVSRCALPHA) oder 2 (ONE).
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            device->SetRenderState(D3DRS_DESTBLEND,
                                   blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
        }
        device->SetTexture(0, textures.find(hash));
        device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
    }
}

void setup_fixed_function(IDirect3DDevice9* device) {
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    // Kein Rückseiten-Culling: alle world*.efx-Techniken setzen CullMode = NONE (fx/*.efx, XOR 0xaa),
    // RenderQueue_BindMaterial 0x40f3d0 setzt CULL nur für den Auto-Effekt (Slot 5).
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_FOGENABLE, FALSE);  // einziges FOGENABLE im Spiel: 0 (0x408bb0, render_pc.md)
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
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
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    for (D3DSAMPLERSTATETYPE s : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER})
        device->SetSamplerState(0, s, D3DTEXF_LINEAR);
}

}  // namespace nfsu
