#include "gfx/car_mesh.h"

#include <cstring>
#include <memory>
#include <stdexcept>
#include <unordered_map>

#include "gfx/texture_cache.h"
#if NFSU_D3D9
#include "gfx/shader.h"
#include "shaders/car_ps.h"
#include "shaders/car_vs.h"
#else
#include "gfx/native_render.h"
#include "platform/os.h"
#include "shaders/car_ps.h"
#include "shaders/car_vs.h"
#endif

namespace nfsu {
namespace {

constexpr uint32_t kStride = 36;

#if NFSU_D3D9
// 36-Byte-Vertex: float3 Position, float3 Normale, D3DCOLOR, float2 UV (Caliko06 car_assets.md Abschnitt 3).
// Gleiches FVF wie car.efx (FVF = XYZ | NORMAL | DIFFUSE | TEX1); die Vertexfarbe liest car.efx nicht.
constexpr DWORD kFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;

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
#endif

}  // namespace

#if NFSU_D3D9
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
#else
namespace {

struct CarParamsData {
    float clip[16];
    float world_view[16];
    float local_eye[4];
    float diffuse_min[4];
    float diffuse_range[4];
    float specular_min[4];
    float specular_range[4];
    float envmap_min[4];
    float envmap_range[4];
    float powers[4];
    float light_poly[10][4];
};
static_assert(sizeof(CarParamsData) == 416, "std140 CarParams layout");

struct CarNativeResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Buffer> params;
    // Bound when no environment cube is active so samplerCube s1 never samples texture 0 (Apple's
    // Metal-backed GL marks that as unloadable and logs a warning).
    std::unique_ptr<render::CubeTexture> fallback_cube;
    render::VertexLayout layout;
    std::unordered_map<uint64_t, std::unique_ptr<render::Pipeline> > pipelines;
    GfxCubeTexture* environment = nullptr;
};

std::unordered_map<uint64_t, CarNativeResources*>& car_cache() {
    static std::unordered_map<uint64_t, CarNativeResources*> cache;
    return cache;
}

CarNativeResources& car_resources(render::Device* device) {
    auto& cache = car_cache();
    auto& slot = cache[device->serial()];
    if (!slot) {
        slot = new CarNativeResources();
        slot->device = device;
        slot->layout = render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                             {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                             {6, 0, 28, 2, render::AttributeType::Float, false, 0}},
                                            {{0, 36}});
        slot->program = gfx::make_program(
            *device, reinterpret_cast<const char*>(g_car_vs), reinterpret_cast<const char*>(g_car_ps),
            {{"a_position", 0}, {"a_normal", 3}, {"a_texcoord0", 6}}, {{"CarParams", 0}}, {{"s0", 0}, {"s1", 1}});
        slot->params = gfx::make_uniform_buffer(*device, sizeof(CarParamsData));
        render::CubeTextureDesc fallback_desc;
        fallback_desc.edge = 1;
        fallback_desc.mip_levels = 1;
        fallback_desc.format = render::Format::RGBA8;
        slot->fallback_cube = device->create_cube_texture(fallback_desc);
        if (slot->fallback_cube) {
            for (int face = 0; face < 6; ++face) {
                const auto f = static_cast<render::CubeFace>(face);
                slot->fallback_cube->lock(f, 0);
                slot->fallback_cube->unlock(f, 0);
            }
        }
    }
    return *slot;
}

void release_car_resources(const render::Device* device) {
    auto& cache = car_cache();
    if (auto it = cache.find(device->serial()); it != cache.end()) {
        delete it->second;
        cache.erase(it);
    }
}

const bool car_cleanup_registered = (gfx::register_device_cleanup(release_car_resources), true);

render::Pipeline* car_pipeline(CarNativeResources& res, bool blend, bool alpha_test, render::CullMode cull) {
    uint64_t key = uint64_t(blend ? 1 : 0);
    key = key * 2 + (alpha_test ? 1 : 0);
    key = key * 3 + uint64_t(cull);
    auto it = res.pipelines.find(key);
    if (it != res.pipelines.end()) return it->second.get();
    render::PipelineDesc pd;
    pd.program = res.program.get();
    pd.layout = &res.layout;
    pd.depth.test = true;
    pd.depth.write = true;
    pd.depth.func = render::CompareFunc::LessEqual;
    pd.blend.enabled = blend;
    pd.blend.src = render::BlendFactor::SrcAlpha;
    pd.blend.dst = render::BlendFactor::InvSrcAlpha;
    pd.cull = cull;
    pd.alpha_test = alpha_test;
    pd.alpha_func = render::CompareFunc::GreaterEqual;
    pd.alpha_ref = 0x40 / 255.0f;
    auto pipe = res.device->create_pipeline(pd);
    render::Pipeline* raw = pipe.get();
    res.pipelines.emplace(key, std::move(pipe));
    return raw;
}

}  // namespace

bool CarMesh::supports(const Solid& s) {
    return s.vertex_stride == kStride && s.vertex_count > 0 && !s.indices.empty();
}

CarMesh::CarMesh(GfxDevice* device, const Solid& solid) : groups_(solid.groups) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": kein Auto-Vertexformat (36 Byte)");
    render::BufferDesc vd;
    vd.size = uint32_t(solid.vertices.size());
    vd.kind = render::BufferKind::Vertex;
    vd.usage = render::BufferUsage::Static;
    vertices_ = device->create_buffer(vd);
    if (!vertices_) throw std::runtime_error(solid.name + ": Vertexpuffer nicht anlegbar");
    vertices_->update(0, solid.vertices.data(), vd.size);
    render::BufferDesc id;
    id.size = uint32_t(solid.indices.size() * 2);
    id.kind = render::BufferKind::Index;
    id.usage = render::BufferUsage::Static;
    id.index32 = false;
    indices_ = device->create_buffer(id);
    if (!indices_) throw std::runtime_error(solid.name + ": Indexpuffer nicht anlegbar");
    indices_->update(0, solid.indices.data(), id.size);
}

void CarMesh::draw(GfxDevice* device, const TextureCache& textures, const CarDrawParams& p,
                   const std::vector<SurfaceLook>& looks, bool translucent_pass) const {
    if (looks.size() != groups_.size()) throw std::logic_error("CarMesh::draw: je Gruppe genau ein SurfaceLook");
    bool any = false;
    for (const SurfaceLook& l : looks) any = any || l.translucent == translucent_pass;
    if (!any) return;

    CarNativeResources& res = car_resources(device);
    const Mat4 world_view = p.world * p.view;
    const Mat4 clip = world_view * p.projection;
    const render::SamplerDesc diffuse_sampler = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    // The environment cube has a single mip level; mipmap filtering would make it incomplete (and Apple's
    // GL reports it as unloadable). D3D9's CLAMP/LINEAR with one level samples level 0 directly.
    const render::SamplerDesc cube_sampler = gfx::clamp_sampler(render::Filter::Linear);
    device->set_vertex_buffer(0, vertices_.get(), 0, kStride);
    device->set_index_buffer(indices_.get());
    device->set_constant_buffer(0, res.params.get());
    GfxCubeTexture* environment = res.environment ? res.environment : res.fallback_cube.get();
    device->set_cube_texture(1, environment, cube_sampler);
    for (size_t i = 0; i < groups_.size(); ++i) {
        const SurfaceLook& look = looks[i];
        if (look.translucent != translucent_pass || !textures.drawable(look.texture)) continue;
        const CarMaterialConstants m = gate_car_material(look.material, look.mesh_flags, p.reflections);
        CarParamsData d{};
        gfx::upload_mat4_row(d.clip, clip.m);
        gfx::upload_mat4_row(d.world_view, world_view.m);
        d.local_eye[0] = p.rig.local_eye.x;
        d.local_eye[1] = p.rig.local_eye.y;
        d.local_eye[2] = p.rig.local_eye.z;
        d.local_eye[3] = 1.0f;
        std::memcpy(d.diffuse_min, m.diffuse_min, sizeof(d.diffuse_min));
        std::memcpy(d.diffuse_range, m.diffuse_range, sizeof(d.diffuse_range));
        std::memcpy(d.specular_min, m.specular_min, sizeof(d.specular_min));
        std::memcpy(d.specular_range, m.specular_range, sizeof(d.specular_range));
        std::memcpy(d.envmap_min, m.envmap_min, sizeof(d.envmap_min));
        std::memcpy(d.envmap_range, m.envmap_range, sizeof(d.envmap_range));
        d.powers[0] = m.specular_power;
        d.powers[1] = m.envmap_power;
        std::memcpy(d.light_poly, p.rig.harmonic.c, sizeof(d.light_poly));
        res.params->update(0, &d, sizeof(d));

        // Translucent cars use D3DCULL_CW, which maps to culling GL front faces after the renderer's Y flip.
        const render::CullMode cull = look.translucent ? render::CullMode::Front : render::CullMode::None;
        device->bind_pipeline(car_pipeline(res, look.translucent, look.alpha_test, cull));
        device->set_texture(0, textures.find(look.texture), diffuse_sampler);
        const MeshGroup& g = groups_[i];
        device->draw_indexed(render::PrimitiveTopology::TriangleList, g.index_count, g.start_index);
    }
}

void begin_car_pass(GfxDevice* device, GfxCubeTexture* environment) {
    car_resources(device).environment = environment;
}

void end_car_pass(GfxDevice* device) {
    car_resources(device).environment = nullptr;
}
#endif

}  // namespace nfsu
