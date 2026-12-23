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
      texture_hashes_(solid.texture_hashes) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": Vertexformat nicht unterstützt");
    // Benachbarte Gruppen mit derselben Textur und lückenlos folgendem Indexbereich werden zu einem
    // Zeichenaufruf zusammengefasst. Innerhalb des Modells ist die Reihenfolge gleich, das Ergebnis also unverändert.
    groups_.reserve(solid.groups.size());
    for (const MeshGroup& g : solid.groups) {
        if (g.index_count == 0) continue;
        if (!groups_.empty()) {
            MeshGroup& prev = groups_.back();
            if (prev.start_index + prev.index_count == g.start_index && group_texture(prev) == group_texture(g) &&
                prev.material_slot == g.material_slot && prev.flags == g.flags) {
                prev.index_count += g.index_count;
                continue;
            }
        }
        groups_.push_back(g);
    }
    lit_ = stride_ != kWorldStride;
    if (stride_ == kSkinnedStride) {
        if (FAILED(device->CreateVertexDeclaration(kSkinnedElements, declaration_.put())))
            throw std::runtime_error(solid.name + ": Vertexdeklaration nicht anlegbar");
    } else {
        fvf_ = lit_ ? kCarFvf : kWorldFvf;
    }

    const UINT vb_bytes = static_cast<UINT>(solid.vertices.size());
    if (FAILED(
            device->CreateVertexBuffer(vb_bytes, D3DUSAGE_WRITEONLY, fvf_, D3DPOOL_MANAGED, vertices_.put(), nullptr)))
        throw std::runtime_error(solid.name + ": Vertexpuffer nicht anlegbar");
    upload(vertices_.get(), solid.vertices.data(), vb_bytes);

    const UINT ib_bytes = static_cast<UINT>(solid.indices.size() * 2);
    if (FAILED(device->CreateIndexBuffer(ib_bytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, indices_.put(),
                                         nullptr)))
        throw std::runtime_error(solid.name + ": Indexpuffer nicht anlegbar");
    upload(indices_.get(), solid.indices.data(), ib_bytes);
}

uint32_t Model::group_texture(const MeshGroup& g) const {
    return g.texture_slot < texture_hashes_.size() ? texture_hashes_[g.texture_slot] : 0;
}

void Model::bind(IDirect3DDevice9* device, const Mat4& world) const {
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): D3DTS_WORLD ist 256, Makro des SDK
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&world));
    device->SetRenderState(D3DRS_LIGHTING, lit_ ? TRUE : FALSE);
    if (declaration_)
        device->SetVertexDeclaration(declaration_.get());
    else
        device->SetFVF(fvf_);
    device->SetStreamSource(0, vertices_.get(), 0, stride_);
    device->SetIndices(indices_.get());
}

void Model::draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world,
                 const MaterialTable* materials, WorldPass pass) const {
    bind(device, world);
    // Auto: Alpha ist Reflexionsmaske (car_assets.md), kein Ausschneiden.
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetTextureStageState(0, D3DTSS_COLOROP, lit_ ? D3DTOP_MODULATE : D3DTOP_MODULATE2X);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    for (const MeshGroup& g : groups_) {
        const uint32_t tex = group_texture(g);
        if (materials) {
            const TextureMaterial* m = materials->find(tex);
            const bool blended = m && m->blend != TextureBlend::None;
            if (blended != (pass == WorldPass::Blended)) continue;
            // Wie RenderQueue_BindMaterial 0x40f43c: Alphatest mit ALPHAREF 0xaa, sonst Mischen nach +0x56.
            device->SetRenderState(D3DRS_ALPHATESTENABLE, m && m->alpha_test ? TRUE : FALSE);
            device->SetRenderState(D3DRS_ALPHAREF, 0xaa);
            device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, blended ? TRUE : FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, blended ? FALSE : TRUE);
            if (blended) {
                device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                device->SetRenderState(D3DRS_DESTBLEND,
                                       m->blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
            }
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        }
        device->SetTexture(0, textures.find(tex));
        device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
    }
    if (materials) {
        device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    }
}

void Model::bind_buffers(IDirect3DDevice9* device) const {
    device->SetStreamSource(0, vertices_.get(), 0, stride_);
    device->SetIndices(indices_.get());
}

void Model::draw_group(IDirect3DDevice9* device, const MeshGroup& g) const {
    // RenderQueue_Flush 0x40ed70: DrawIndexedPrimitive(TRIANGLELIST, 0, 0, Vertexzahl, Start, Anzahl / 3).
    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
}

float visible_share(IDirect3DDevice9* device, const Mat4& view, const Mat4& projection, const ProbeRect& rect) {
    ComPtr<IDirect3DStateBlock9> saved;
    ComPtr<IDirect3DQuery9> query;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, saved.put())) ||
        FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, query.put())))
        return 1.0f;
    const Vec3 right = Vec3{view.m[0][0], view.m[1][0], view.m[2][0]} * rect.half_width;
    const Vec3 up = Vec3{view.m[0][1], view.m[1][1], view.m[2][1]} * rect.half_height;
    const Vec3 quad[4] = {rect.center - right - up, rect.center - right + up, rect.center + right - up,
                          rect.center + right + up};
    setup_fixed_function(device);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetTexture(0, nullptr);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    const Mat4 world = Mat4::identity();
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): D3DTS_WORLD ist 256, Makro des SDK
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&world));
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&projection));
    device->SetFVF(D3DFVF_XYZ);
    // Erst mit Tiefentest, dann alles.
    DWORD pixels[2] = {};
    for (int i = 0; i < 2; ++i) {
        device->SetRenderState(D3DRS_ZFUNC, i == 0 ? D3DCMP_LESSEQUAL : D3DCMP_ALWAYS);
        query->Issue(D3DISSUE_BEGIN);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vec3));
        query->Issue(D3DISSUE_END);
        HRESULT ready = S_FALSE;
        while (ready == S_FALSE) ready = query->GetData(&pixels[i], sizeof(DWORD), D3DGETDATA_FLUSH);
    }
    saved->Apply();
    return pixels[1] != 0 ? static_cast<float>(pixels[0]) / static_cast<float>(pixels[1]) : 1.0f;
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
