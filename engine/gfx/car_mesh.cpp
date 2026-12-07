#include "gfx/car_mesh.h"

#include <cstring>
#include <memory>
#include <stdexcept>

#include "gfx/shader.h"
#include "gfx/texture_cache.h"
#include "shaders/car_ps.h"
#include "shaders/car_vs.h"

namespace nfsu {
namespace {

// 36-Byte-Vertex: float3 Position, float3 Normale, D3DCOLOR, float2 UV (Caliko06 car_assets.md Abschnitt 3).
// Gleiches FVF wie car.efx (FVF = XYZ | NORMAL | DIFFUSE | TEX1); die Vertexfarbe liest car.efx nicht.
constexpr DWORD kFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr uint32_t kStride = 36;

// Register von shaders/car.vs.hlsl und car.ps.hlsl.
constexpr UINT kVsWorldView = 4, kVsLocalEye = 8, kVsHarmonic = 9, kVsDiffuseMin = 19, kVsPowers = 25;
constexpr UINT kPsEnvmapMin = 0;

template <typename T>
void upload(T* buffer, const void* data, size_t bytes) {
    void* p = nullptr;
    if (FAILED(buffer->Lock(0, 0, &p, 0))) throw std::runtime_error("Puffer nicht sperrbar");
    std::memcpy(p, data, bytes);
    buffer->Unlock();
}

}  // namespace

std::unique_ptr<ShaderProgram> make_car_program(IDirect3DDevice9* device) {
    return std::make_unique<ShaderProgram>(device, g_car_vs, g_car_ps);
}

bool CarMesh::supports(const Solid& s) {
    return s.vertex_stride == kStride && s.vertex_count > 0 && !s.indices.empty();
}

CarMesh::CarMesh(IDirect3DDevice9* device, const Solid& solid)
    : vertex_count_(solid.vertex_count), groups_(solid.groups) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": kein Auto-Vertexformat (36 Byte)");
    const UINT vb_bytes = static_cast<UINT>(solid.vertices.size());
    if (FAILED(
            device->CreateVertexBuffer(vb_bytes, D3DUSAGE_WRITEONLY, kFvf, D3DPOOL_MANAGED, vertices_.put(), nullptr)))
        throw std::runtime_error(solid.name + ": Vertexpuffer nicht anlegbar");
    upload(vertices_.get(), solid.vertices.data(), vb_bytes);
    const UINT ib_bytes = static_cast<UINT>(solid.indices.size() * 2);
    if (FAILED(device->CreateIndexBuffer(ib_bytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, indices_.put(),
                                         nullptr)))
        throw std::runtime_error(solid.name + ": Indexpuffer nicht anlegbar");
    upload(indices_.get(), solid.indices.data(), ib_bytes);
}

void CarMesh::draw(IDirect3DDevice9* device, const TextureCache& textures, const CarDrawParams& p,
                   const std::vector<SurfaceLook>& looks, bool translucent_pass) const {
    if (looks.size() != groups_.size()) throw std::logic_error("CarMesh::draw: je Gruppe genau ein SurfaceLook");
    bool any = false;
    for (const SurfaceLook& l : looks) any = any || l.translucent == translucent_pass;
    if (!any) return;

    // 0x410400: WorldViewProj = Welt * ViewProj, WorldView = Welt * View.
    const Mat4 world_view = p.world * p.view;
    set_vs_matrix(device, 0, world_view * p.projection);
    set_vs_matrix(device, kVsWorldView, world_view);
    // 0x40f7c0: LocalEyePos (w = 1) und HarmonicCoeff[10].
    set_vs_vector(device, kVsLocalEye, p.rig.local_eye.x, p.rig.local_eye.y, p.rig.local_eye.z, 1.0f);
    device->SetVertexShaderConstantF(kVsHarmonic, &p.rig.harmonic.c[0][0], 10);

    device->SetFVF(kFvf);
    device->SetStreamSource(0, vertices_.get(), 0, kStride);
    device->SetIndices(indices_.get());
    for (size_t i = 0; i < groups_.size(); ++i) {
        const SurfaceLook& look = looks[i];
        // Unbekannte Textur (leere Aufkleberplätze) zeichnet das Spiel nicht (0x40c910, siehe kDefaultAlphaHash).
        if (look.translucent != translucent_pass || !textures.drawable(look.texture)) continue;
        // 0x40fae0: Materialkonstanten nach der Flag-Regel.
        const CarMaterialConstants m = gate_car_material(look.material, look.mesh_flags, p.reflections);
        const float block[6][4] = {{m.diffuse_min[0], m.diffuse_min[1], m.diffuse_min[2], m.diffuse_min[3]},
                                   {m.diffuse_range[0], m.diffuse_range[1], m.diffuse_range[2], m.diffuse_range[3]},
                                   {m.specular_min[0], m.specular_min[1], m.specular_min[2], m.specular_min[3]},
                                   {m.specular_range[0], m.specular_range[1], m.specular_range[2], m.specular_range[3]},
                                   {m.envmap_min[0], m.envmap_min[1], m.envmap_min[2], m.envmap_min[3]},
                                   {m.envmap_range[0], m.envmap_range[1], m.envmap_range[2], m.envmap_range[3]}};
        device->SetVertexShaderConstantF(kVsDiffuseMin, &block[0][0], 6);
        set_vs_vector(device, kVsPowers, m.specular_power, m.envmap_power, 0, 0);
        device->SetPixelShaderConstantF(kPsEnvmapMin, &block[4][0], 2);

        // RenderQueue_BindMaterial 0x40f3d0 für den Auto-Effekt (Slot 5): durchsichtig -> Alphablending (0x410550),
        // CULL 2 (CW), Tiefe schreiben; sonst CULL 1 (NONE), Tiefe schreiben.
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, look.translucent ? TRUE : FALSE);
        device->SetRenderState(D3DRS_CULLMODE, look.translucent ? D3DCULL_CW : D3DCULL_NONE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE, look.alpha_test ? TRUE : FALSE);
        device->SetTexture(0, textures.find(look.texture));
        const MeshGroup& g = groups_[i];
        device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
    }
}

void begin_car_pass(IDirect3DDevice9* device, const ShaderProgram& program, IDirect3DCubeTexture9* environment) {
    program.bind(device);
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    // BaseSrcBlend/BaseDestBlend setzt 0x410550 aus Registern, deren Werte nicht gelesen sind: übliches Mischen
    // (vermutet).
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    // car.efx sampler samp: WRAP, LINEAR (MIP, MIN, MAG).
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    for (D3DSAMPLERSTATETYPE s : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER})
        device->SetSamplerState(0, s, D3DTEXF_LINEAR);
    // envmap_sampler: CLAMP, LINEAR.
    device->SetTexture(1, environment);
    device->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    device->SetSamplerState(1, D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP);
    for (D3DSAMPLERSTATETYPE s : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER})
        device->SetSamplerState(1, s, D3DTEXF_LINEAR);
}

void end_car_pass(IDirect3DDevice9* device) {
    unbind_shaders(device);
    device->SetTexture(1, nullptr);
    device->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    device->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    device->SetSamplerState(1, D3DSAMP_ADDRESSW, D3DTADDRESS_WRAP);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
}

}  // namespace nfsu
