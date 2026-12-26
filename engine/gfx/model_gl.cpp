#include "gfx/model.h"

#include <cstddef>
#include <memory>
#include <unordered_map>

#include "gfx/native_render.h"
#include "gfx/texture_cache.h"
#include "platform/os.h"
#include "shaders/model1x_ps.h"
#include "shaders/model2x_ps.h"
#include "shaders/model_vs.h"
#include "shaders/probe_ps.h"
#include "shaders/probe_vs.h"

namespace nfsu {

namespace {

render::VertexLayout make_layout(uint32_t stride) {
    if (stride == solid_stride::World)
        return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                     {4, 0, 12, 4, render::AttributeType::UByteBGRA, true, 0},
                                     {6, 0, 16, 2, render::AttributeType::Float, false, 0}},
                                    {{0, 24}});
    if (stride == solid_stride::Car)
        return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                     {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                     {4, 0, 24, 4, render::AttributeType::UByteBGRA, true, 0},
                                     {6, 0, 28, 2, render::AttributeType::Float, false, 0}},
                                    {{0, 36}});
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 24, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 28, 2, render::AttributeType::Float, false, 0},
                                 {1, 0, 36, 3, render::AttributeType::Float, false, 0},
                                 {2, 0, 48, 3, render::AttributeType::Float, false, 0}},
                                {{0, 60}});
}

struct ModelDeviceResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program2x;
    std::unique_ptr<render::Program> program1x;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layouts[3];
    std::unordered_map<uint64_t, std::unique_ptr<render::Pipeline>> pipelines;

    ModelDeviceResources() : layouts{make_layout(24), make_layout(36), make_layout(60)} {}
};

// Resources live as long as their GL context. The serial of the device prevents aliasing when a test creates
// another device at the same address; Device notifies us before the context goes away so entries are freed.
std::unordered_map<uint64_t, ModelDeviceResources*>& model_cache() {
    static std::unordered_map<uint64_t, ModelDeviceResources*> cache;
    return cache;
}

ModelDeviceResources& model_resources(render::Device* device) {
    auto& cache = model_cache();
    auto& slot = cache[device->serial()];
    if (!slot) {
        slot = new ModelDeviceResources();
        slot->device = device;
        const std::initializer_list<render::AttributeBinding> attrs = {{"a_position", 0},     {"a_blendweight", 1},
                                                                       {"a_blendindices", 2}, {"a_normal", 3},
                                                                       {"a_color0", 4},       {"a_texcoord0", 6}};
        slot->program2x =
            gfx::make_program(*device, reinterpret_cast<const char*>(g_model_vs),
                              reinterpret_cast<const char*>(g_model2x_ps), attrs, {{"ModelTransform", 0}}, {{"s0", 0}});
        slot->program1x =
            gfx::make_program(*device, reinterpret_cast<const char*>(g_model_vs),
                              reinterpret_cast<const char*>(g_model1x_ps), attrs, {{"ModelTransform", 0}}, {{"s0", 0}});
        slot->params = gfx::make_uniform_buffer(*device, 80);
    }
    return *slot;
}

render::Pipeline* model_pipeline(ModelDeviceResources& res, bool modulate2x, uint32_t stride, bool blend, bool additive,
                                 bool alpha_test, bool depth_test, bool depth_write) {
    const int layout_index = stride == solid_stride::World ? 0 : (stride == solid_stride::Car ? 1 : 2);
    uint64_t key = uint64_t(modulate2x ? 1 : 0);
    key = key * 3 + uint64_t(layout_index);
    key = key * 2 + (blend ? 1 : 0);
    key = key * 2 + (additive ? 1 : 0);
    key = key * 2 + (alpha_test ? 1 : 0);
    key = key * 2 + (depth_test ? 1 : 0);
    key = key * 2 + (depth_write ? 1 : 0);
    auto it = res.pipelines.find(key);
    if (it != res.pipelines.end()) return it->second.get();
    render::PipelineDesc pd;
    pd.program = (modulate2x ? res.program2x : res.program1x).get();
    pd.layout = &res.layouts[layout_index];
    pd.depth.test = depth_test;
    pd.depth.write = depth_write;
    pd.depth.func = render::CompareFunc::LessEqual;
    pd.blend.enabled = blend;
    pd.blend.src = render::BlendFactor::SrcAlpha;
    pd.blend.dst = additive ? render::BlendFactor::One : render::BlendFactor::InvSrcAlpha;
    pd.cull = render::CullMode::None;
    pd.alpha_test = alpha_test;
    pd.alpha_func = render::CompareFunc::GreaterEqual;
    pd.alpha_ref = 0xaa / 255.0f;
    auto pipe = res.device->create_pipeline(pd);
    render::Pipeline* raw = pipe.get();
    res.pipelines.emplace(key, std::move(pipe));
    return raw;
}

struct ProbeResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layout;
    std::unique_ptr<render::Pipeline> less_equal;
    std::unique_ptr<render::Pipeline> always;
    std::unique_ptr<render::Query> visible_query;
    std::unique_ptr<render::Query> total_query;
    bool pending = false;
    float last_share = 1.0f;
};

std::unordered_map<uint64_t, ProbeResources*>& probe_cache() {
    static std::unordered_map<uint64_t, ProbeResources*> cache;
    return cache;
}

ProbeResources& probe_resources(render::Device* device) {
    auto& cache = probe_cache();
    auto& slot = cache[device->serial()];
    if (!slot) {
        slot = new ProbeResources();
        slot->device = device;
        slot->layout = render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0}}, {{0, 12}});
        slot->program =
            gfx::make_program(*device, reinterpret_cast<const char*>(g_probe_vs),
                              reinterpret_cast<const char*>(g_probe_ps), {{"a_position", 0}}, {{"ProbeTransform", 0}});
        slot->params = gfx::make_uniform_buffer(*device, 64);
        for (int i = 0; i < 2; ++i) {
            render::PipelineDesc pd;
            pd.program = slot->program.get();
            pd.layout = &slot->layout;
            pd.depth.test = true;
            pd.depth.write = false;
            pd.depth.func = i == 0 ? render::CompareFunc::LessEqual : render::CompareFunc::Always;
            pd.cull = render::CullMode::None;
            pd.color_mask = {false, false, false, false};
            auto pipe = device->create_pipeline(pd);
            if (i == 0)
                slot->less_equal = std::move(pipe);
            else
                slot->always = std::move(pipe);
        }
        slot->visible_query = device->create_query();
        slot->total_query = device->create_query();
    }
    return *slot;
}

void release_model_resources(const render::Device* device) {
    const uint64_t serial = device->serial();
    if (auto it = model_cache().find(serial); it != model_cache().end()) {
        delete it->second;
        model_cache().erase(it);
    }
    if (auto it = probe_cache().find(serial); it != probe_cache().end()) {
        delete it->second;
        probe_cache().erase(it);
    }
}

const bool model_cleanup_registered = (gfx::register_device_cleanup(release_model_resources), true);

}  // namespace

Model::Model(GfxDevice* device, const Solid& solid) : Model(device, solid, true) {}

Model::Model(GfxDevice* device, const Solid& solid, bool create_buffers)
    : mesh_flags_(solid.mesh_flags), stride_(solid.vertex_stride), texture_hashes_(solid.texture_hashes) {
    if (!supports(solid)) throw std::runtime_error(solid.name + ": Vertexformat nicht unterstützt");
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
    lit_ = stride_ != solid_stride::World;
    if (!create_buffers) return;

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

void Model::require_buffers() const {
    if (!vertices_ || !indices_) throw std::logic_error("Model: Puffer nicht angelegt (create_buffers=false)");
}

void Model::draw(GfxDevice* device, const TextureCache& textures, const Mat4& world, const Mat4& view,
                 const Mat4& projection, const MaterialTable* materials, WorldPass pass, bool depth_test,
                 bool depth_write) const {
    require_buffers();
    ModelDeviceResources& res = model_resources(device);
    const Mat4 clip = world * view * projection;
    float params[20];
    gfx::upload_mat4_row(params, clip.m);
    params[16] = params[17] = params[18] = params[19] = 0.0f;
    res.params->update(0, params, sizeof(params));
    const render::SamplerDesc sampler = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    device->set_constant_buffer(0, res.params.get());
    device->set_vertex_buffer(0, vertices_.get(), 0, stride_);
    device->set_index_buffer(indices_.get());

    for (const MeshGroup& g : groups_) {
        const uint32_t tex = group_texture(g);
        bool blend = false, additive = false, alpha_test = false;
        if (materials) {
            const TextureMaterial* m = materials->find(tex);
            blend = m && m->blend != TextureBlend::None;
            if (blend != (pass == WorldPass::Blended)) continue;
            alpha_test = m && m->alpha_test;
            additive = m && m->blend == TextureBlend::Additive;
        } else if (pass == WorldPass::Blended) {
            continue;
        }
        render::Pipeline* pipe =
            model_pipeline(res, !lit_, stride_, blend, additive, alpha_test, depth_test, depth_write && !blend);
        device->bind_pipeline(pipe);
        device->set_texture(0, textures.find(tex), sampler);
        device->draw_indexed(render::PrimitiveTopology::TriangleList, g.index_count, g.start_index);
    }
}

void Model::bind_buffers(GfxDevice* device) const {
    require_buffers();
    device->set_vertex_buffer(0, vertices_.get(), 0, stride_);
    device->set_index_buffer(indices_.get());
}

void Model::draw_group(GfxDevice* device, const MeshGroup& g) const {
    require_buffers();
    device->draw_indexed(render::PrimitiveTopology::TriangleList, g.index_count, g.start_index);
}

float visible_share(GfxDevice* device, const Mat4& view, const Mat4& projection, const ProbeRect& rect) {
    ProbeResources& res = probe_resources(device);
    if (!res.visible_query || !res.total_query) return 1.0f;
    // Read the previous frame's queries without waiting; never block the main thread on the GPU.
    if (res.pending) {
        if (!res.visible_query->available() || !res.total_query->available()) return res.last_share;
        const uint32_t seen = res.visible_query->result();
        const uint32_t total = res.total_query->result();
        res.last_share = total != 0 ? static_cast<float>(seen) / static_cast<float>(total) : 1.0f;
        res.pending = false;
    }
    const render::StateSnapshot saved = device->save_state();
    const Vec3 right = Vec3{view.m[0][0], view.m[1][0], view.m[2][0]} * rect.half_width;
    const Vec3 up = Vec3{view.m[0][1], view.m[1][1], view.m[2][1]} * rect.half_height;
    const Vec3 quad[4] = {rect.center - right - up, rect.center - right + up, rect.center + right - up,
                          rect.center + right + up};
    float params[16];
    gfx::upload_mat4_row(params, (view * projection).m);
    res.params->update(0, params, sizeof(params));
    for (int i = 0; i < 2; ++i) {
        render::Query* query = i == 0 ? res.visible_query.get() : res.total_query.get();
        device->bind_pipeline(i == 0 ? res.less_equal.get() : res.always.get());
        device->set_constant_buffer(0, res.params.get());
        query->begin();
        device->draw_immediate(render::PrimitiveTopology::TriangleStrip, 4, quad, sizeof(Vec3));
        query->end();
    }
    device->restore_state(saved);
    res.pending = true;
    return res.last_share;
}
}  // namespace nfsu
