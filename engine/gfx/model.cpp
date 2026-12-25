#include "gfx/model.h"

#include <cstring>
#include <stdexcept>

#include "gfx/texture_cache.h"
#if !NFSU_D3D9
#include <cstddef>
#include <memory>
#include <unordered_map>
#include "gfx/native_render.h"
#endif

namespace nfsu {
void MaterialTable::add_all(const std::vector<TextureMaterial>& materials) {
    for (const TextureMaterial& m : materials) by_hash_[m.hash] = m;
}

const TextureMaterial* MaterialTable::find(uint32_t texture_hash) const {
    auto it = by_hash_.find(texture_hash);
    return it != by_hash_.end() ? &it->second : nullptr;
}

bool Model::supports(const Solid& s) {
    return (s.vertex_stride == solid_stride::Car || s.vertex_stride == solid_stride::World ||
            s.vertex_stride == solid_stride::Skinned) &&
           s.vertex_count > 0 && !s.indices.empty();
}

uint32_t Model::group_texture(const MeshGroup& g) const {
    return g.texture_slot < texture_hashes_.size() ? texture_hashes_[g.texture_slot] : 0;
}

#if NFSU_D3D9
namespace {
constexpr DWORD kCarFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr DWORD kWorldFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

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

Model::Model(GfxDevice* device, const Solid& solid)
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
    lit_ = stride_ != solid_stride::World;
    if (stride_ == solid_stride::Skinned) {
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

void Model::bind(GfxDevice* device, const Mat4& world) const {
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

void Model::draw(GfxDevice* device, const TextureCache& textures, const Mat4& world, const MaterialTable* materials,
                 WorldPass pass) const {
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

void Model::bind_buffers(GfxDevice* device) const {
    device->SetStreamSource(0, vertices_.get(), 0, stride_);
    device->SetIndices(indices_.get());
}

void Model::draw_group(GfxDevice* device, const MeshGroup& g) const {
    // RenderQueue_Flush 0x40ed70: DrawIndexedPrimitive(TRIANGLELIST, 0, 0, Vertexzahl, Start, Anzahl / 3).
    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, vertex_count_, g.start_index, g.index_count / 3);
}

float visible_share(GfxDevice* device, const Mat4& view, const Mat4& projection, const ProbeRect& rect) {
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

void setup_fixed_function(GfxDevice* device) {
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
#else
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

const char* const kModelVs = R"GLSL(
layout(std140) uniform ModelTransform {
    mat4 clip;
    vec4 uv_shift;
} model;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec4 v_uv;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * model.clip);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0;
}
)GLSL";

const char* const kModelFs2x = R"GLSL(
uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    render_out(vec4(texel.rgb * v_rgba.rgb * 2.0, texel.a * v_rgba.a));
}
)GLSL";

const char* const kModelFs1x = R"GLSL(
uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    render_out(vec4(texel.rgb * v_rgba.rgb, texel.a * v_rgba.a));
}
)GLSL";

struct ModelDeviceResources {
    render::Device* device = nullptr;
    std::unique_ptr<render::Program> program2x;
    std::unique_ptr<render::Program> program1x;
    std::unique_ptr<render::Buffer> params;
    render::VertexLayout layouts[3];
    std::unordered_map<uint64_t, std::unique_ptr<render::Pipeline> > pipelines;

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
        slot->program2x = gfx::make_program(*device, kModelVs, kModelFs2x, attrs, {{"ModelTransform", 0}}, {{"s0", 0}});
        slot->program1x = gfx::make_program(*device, kModelVs, kModelFs1x, attrs, {{"ModelTransform", 0}}, {{"s0", 0}});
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

const char* const kProbeVs = R"GLSL(
layout(std140) uniform ProbeTransform {
    mat4 view_proj;
} probe;
in vec4 a_position;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * probe.view_proj);
}
)GLSL";

const char* const kProbeFs = R"GLSL(
void main() {
    render_out(vec4(1.0, 1.0, 1.0, 1.0));
}
)GLSL";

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
        slot->program = gfx::make_program(*device, kProbeVs, kProbeFs, {{"a_position", 0}}, {{"ProbeTransform", 0}});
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
#endif

}  // namespace nfsu
