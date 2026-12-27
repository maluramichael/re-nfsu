#include "gfx/car_mesh.h"

#include <cstddef>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "gfx/draw_helpers.h"
#include "gfx/texture_cache.h"
#include "platform/os.h"
#include "shaders/car_ps.h"
#include "shaders/car_vs.h"
#include "shaders/carsmooth_ps.h"
#include "shaders/carsmooth_vs.h"

namespace nfsu {
namespace {
constexpr uint32_t kStride = 36;
}  // namespace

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

// Registers of shaders/car.vs.hlsl and car.ps.hlsl.
std::vector<render::ConstantRange> car_constants() {
    constexpr auto kPixel = render::ShaderStage::Fragment;
    return {{offsetof(CarParamsData, clip), 0, 4},         {offsetof(CarParamsData, world_view), 4, 4},
            {offsetof(CarParamsData, local_eye), 8, 1},    {offsetof(CarParamsData, light_poly), 9, 10},
            {offsetof(CarParamsData, diffuse_min), 19, 4},  // up to specular_range
            {offsetof(CarParamsData, powers), 25, 1},      {offsetof(CarParamsData, envmap_min), 0, 2, 0, kPixel}};
}

// Registers of shaders/carsmooth.vs.hlsl and carsmooth.ps.hlsl.
std::vector<render::ConstantRange> smooth_car_constants() {
    constexpr auto kPixel = render::ShaderStage::Fragment;
    return {{offsetof(CarParamsData, clip), 0, 4},
            {offsetof(CarParamsData, local_eye), 8, 1},
            {offsetof(CarParamsData, light_poly), 9, 10},
            {offsetof(CarParamsData, envmap_min), 0, 2, 0, kPixel},
            {offsetof(CarParamsData, diffuse_min), 2, 4, 0, kPixel},  // up to specular_range
            {offsetof(CarParamsData, powers), 6, 1, 0, kPixel},
            {offsetof(CarParamsData, world_view), 7, 4, 0, kPixel},
            {offsetof(CarParamsData, light_poly), 11, 10, 0, kPixel}};
}

struct CarResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Buffer> params;
    // Bound when no environment cube is active so samplerCube s1 never samples texture 0 (Apple's
    // Metal-backed GL marks that as unloadable and logs a warning).
    std::unique_ptr<render::CubeTexture> fallback_cube;
    render::VertexLayout layout;
    std::unordered_map<uint64_t, std::unique_ptr<render::Pipeline>> pipelines;
    GfxCubeTexture* environment = nullptr;
};

std::unordered_map<uint64_t, std::unique_ptr<CarResources>>& car_cache() {
    static std::unordered_map<uint64_t, std::unique_ptr<CarResources>> cache;
    return cache;
}

CarResources& car_resources(render::Device* device) {
    auto& cache = car_cache();
    auto& slot = cache[device->serial()];
    if (!slot) {
        slot = std::make_unique<CarResources>();
        slot->device = device;
        slot->layout = render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                             {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                             {6, 0, 28, 2, render::AttributeType::Float, false, 0}},
                                            {{0, 36}});
        const bool smooth = device->look() == render::Look::Enhanced;
        slot->program =
            gfx::make_program(*device, smooth ? g_carsmooth_vs : g_car_vs, smooth ? g_carsmooth_ps : g_car_ps,
                              {{{"a_position", 0}, {"a_normal", 3}, {"a_texcoord0", 6}},
                               {{"CarParams", 0, smooth ? smooth_car_constants() : car_constants()}},
                               {{"s0", 0}, {"s1", 1}}});
        slot->params = gfx::make_uniform_buffer(*device, sizeof(CarParamsData));
        render::CubeTextureDesc fallback_desc;
        fallback_desc.edge = 1;
        fallback_desc.mip_levels = 1;
        fallback_desc.format = render::Format::BGRA8;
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
    car_cache().erase(device->serial());
}

const bool car_cleanup_registered = (gfx::register_device_cleanup(release_car_resources), true);

render::Pipeline* car_pipeline(CarResources& res, bool blend, bool alpha_test, render::CullMode cull) {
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

CarMesh::CarMesh(GfxDevice* device, const Solid& solid) : groups_(solid.groups) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": kein Auto-Vertexformat (36 Byte)");
    gfx::upload_solid(*device, solid, vertices_, indices_);
}

void CarMesh::draw(GfxDevice* device, const TextureCache& textures, const CarDrawParams& p,
                   const std::vector<SurfaceLook>& looks, bool translucent_pass) const {
    if (looks.size() != groups_.size()) throw std::logic_error("CarMesh::draw: je Gruppe genau ein SurfaceLook");
    bool any = false;
    for (const SurfaceLook& l : looks) any = any || l.translucent == translucent_pass;
    if (!any) return;

    CarResources& res = car_resources(device);
    const Mat4 world_view = p.world * p.view;
    const Mat4 clip = world_view * p.projection;
    const render::SamplerDesc diffuse_sampler = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    // In the original look the environment cube has a single mip level; mipmap filtering would make it incomplete (and
    // Apple's GL reports it as unloadable). D3D9's CLAMP/LINEAR with one level samples level 0 directly.
    const bool levels = device->look() == render::Look::Enhanced && res.environment;
    const render::SamplerDesc cube_sampler =
        gfx::clamp_sampler(render::Filter::Linear, levels ? render::MipFilter::Linear : render::MipFilter::None);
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
        // Enhanced look: glass is cut off at white before it is blended, as in a target with 8 bits. Else a bright
        // reflection makes it opaque.
        d.powers[2] = look.translucent ? 1.0f : 16.0f;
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

void CarMesh::draw_shape(GfxDevice* device, const std::vector<SurfaceLook>& looks) const {
    device->set_vertex_buffer(0, vertices_.get(), 0, kStride);
    device->set_index_buffer(indices_.get());
    for (size_t i = 0; i < groups_.size(); ++i)
        if (!looks[i].translucent)
            device->draw_indexed(render::PrimitiveTopology::TriangleList, groups_[i].index_count,
                                 groups_[i].start_index);
}

void begin_car_pass(GfxDevice* device, GfxCubeTexture* environment) {
    car_resources(device).environment = environment;
}

void end_car_pass(GfxDevice* device) {
    car_resources(device).environment = nullptr;
}
}  // namespace nfsu
