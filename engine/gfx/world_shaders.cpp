#include "gfx/world_shaders.h"

#include <cstring>
#include <stdexcept>

#include "core/log.h"
#include "platform/os.h"
#include "shaders/world_ps.h"
#include "shaders/world_vs.h"
#include "shaders/worldbone_ps.h"
#include "shaders/worldbone_vs.h"
#include "shaders/worldheadlight_ps.h"
#include "shaders/worldheadlight_vs.h"
#include "shaders/worldheadlightreflect_ps.h"
#include "shaders/worldheadlightreflect_vs.h"
#include "shaders/worldreflect_ps.h"
#include "shaders/worldreflect_vs.h"

#ifdef _WIN32
namespace nfsu {
namespace {

// 24-Byte-Vertex der Stadt (world.efx VS_INPUT position, color, texcoord).
const D3DVERTEXELEMENT9 kWorldElements[] = {
    {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
    {0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
    {0, 16, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
    D3DDECL_END()};

const D3DVERTEXELEMENT9 kLitElements[] = {{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
                                          {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
                                          {0, 28, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
                                          D3DDECL_END()};

// 60-Byte-Vertex (worldbone.efx VS_INPUT position, normal, color, texcoord, blendweight, blendindices).
const D3DVERTEXELEMENT9 kBoneElements[] = {
    {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
    {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0},
    {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
    {0, 28, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
    {0, 36, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BLENDWEIGHT, 0},
    {0, 48, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BLENDINDICES, 0},
    D3DDECL_END()};

}  // namespace

WorldShaders::WorldShaders(IDirect3DDevice9* device, const std::array<uint32_t, 64>& ramp_texels) {
    programs_[World] = std::make_unique<ShaderProgram>(device, g_world_vs, g_world_ps);
    programs_[Reflect] = std::make_unique<ShaderProgram>(device, g_worldreflect_vs, g_worldreflect_ps);
    programs_[Headlight] = std::make_unique<ShaderProgram>(device, g_worldheadlight_vs, g_worldheadlight_ps);
    programs_[HeadlightReflect] =
        std::make_unique<ShaderProgram>(device, g_worldheadlightreflect_vs, g_worldheadlightreflect_ps);
    programs_[Bone] = std::make_unique<ShaderProgram>(device, g_worldbone_vs, g_worldbone_ps);
    if (FAILED(device->CreateVertexDeclaration(kWorldElements, world_decl_.put())) ||
        FAILED(device->CreateVertexDeclaration(kBoneElements, bone_decl_.put())) ||
        FAILED(device->CreateVertexDeclaration(kLitElements, lit_decl_.put())))
        throw std::runtime_error("Vertexdeklaration der Welt nicht anlegbar");

    // RampTexture_Create 0x40e560: CreateTexture(64, 1, 1 Stufe, 0, A8R8G8B8). Das Spiel nimmt D3DPOOL_MANAGED (1).
    if (FAILED(device->CreateTexture(64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, ramp_.put(), nullptr)))
        throw std::runtime_error("Scheinwerfer-Rampe nicht anlegbar");
    D3DLOCKED_RECT lr = {};
    if (FAILED(ramp_->LockRect(0, &lr, nullptr, 0))) throw std::runtime_error("Scheinwerfer-Rampe nicht sperrbar");
    std::memcpy(lr.pBits, ramp_texels.data(), sizeof(ramp_texels));
    ramp_->UnlockRect(0);
}

void WorldShaders::bind(IDirect3DDevice9* device, Program p) const {
    programs_[p]->bind(device);
}

bool WorldShaders::ensure_reflection_target(IDirect3DDevice9* device) {
    if (reflection_) return true;
    if (reflection_failed_) return false;
    if (FAILED(device->CreateTexture(kReflectionWidth, kReflectionHeight, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                     D3DPOOL_DEFAULT, reflection_.put(), nullptr)) ||
        FAILED(reflection_->GetSurfaceLevel(0, reflection_surface_.put())) ||
        FAILED(device->CreateDepthStencilSurface(kReflectionWidth, kReflectionHeight, D3DFMT_D24S8, D3DMULTISAMPLE_NONE,
                                                 0, TRUE, reflection_depth_.put(), nullptr))) {
        log_line("Straßenspiegelung: Ziel 320 x 240 nicht anlegbar, zeichne ohne");
        release_default_pool();
        reflection_failed_ = true;
        return false;
    }
    return true;
}

void WorldShaders::release_default_pool() {
    reflection_surface_.reset();
    reflection_depth_.reset();
    reflection_.reset();
}

}  // namespace nfsu
#else
#include <cstddef>

#include "gfx/native_render.h"
#include "platform/os.h"

namespace nfsu {
namespace {

struct WorldParamsData {
    float clip[16];
    float uv_shift[4];
};

struct HeadlightParamsData {
    float clip[16];
    float lamp_clip[16];
    float uv_shift[4];
    float light_color[4];
};
static_assert(sizeof(HeadlightParamsData) == 160, "std140 HeadlightTransform layout");

struct BoneParamsData {
    float clip[16];
    float local_eye[4];
    float diffuse_min[4];
    float diffuse_range[4];
    float light_poly[10][4];
    float bones[16][16];
};
static_assert(sizeof(BoneParamsData) == 1296, "std140 BoneParams layout");

const char* const kAttrPosition = "a_position";
const char* const kAttrColor = "a_color0";
const char* const kAttrUv = "a_texcoord0";

render::VertexLayout layout24() {
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 12, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 16, 2, render::AttributeType::Float, false, 0}},
                                {{0, 24}});
}

render::VertexLayout layout36() {
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 24, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 28, 2, render::AttributeType::Float, false, 0}},
                                {{0, 36}});
}

render::VertexLayout layout60() {
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 24, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 28, 2, render::AttributeType::Float, false, 0},
                                 {1, 0, 36, 3, render::AttributeType::Float, false, 0},
                                 {2, 0, 48, 3, render::AttributeType::Float, false, 0}},
                                {{0, 60}});
}

}  // namespace

WorldShaders::WorldShaders(render::Device* device, const std::array<uint32_t, 64>& ramp_texels)
    : device_(device), layout24_(layout24()), layout36_(layout36()), layout60_(layout60()) {
    const std::initializer_list<render::AttributeBinding> attrs = {{kAttrPosition, 0},    {"a_blendweight", 1},
                                                                   {"a_blendindices", 2}, {"a_normal", 3},
                                                                   {kAttrColor, 4},       {kAttrUv, 6}};
    auto make = [&](const BYTE* vs, const BYTE* ps, const char* block,
                    std::initializer_list<render::SamplerBinding> samplers) {
        auto vs_shader = gfx::make_program(*device_, reinterpret_cast<const char*>(vs),
                                           reinterpret_cast<const char*>(ps), attrs, {{block, 0}}, samplers);
        return vs_shader;
    };
    programs_[World] = make(g_world_vs, g_world_ps, "WorldTransform", {{"s0", 0}});
    programs_[Reflect] = make(g_worldreflect_vs, g_worldreflect_ps, "WorldTransform", {{"s0", 0}, {"s1", 1}});
    programs_[Headlight] =
        make(g_worldheadlight_vs, g_worldheadlight_ps, "HeadlightTransform", {{"s0", 0}, {"s1", 1}, {"s2", 2}});
    programs_[HeadlightReflect] = make(g_worldheadlightreflect_vs, g_worldheadlightreflect_ps, "HeadlightTransform",
                                       {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}});
    programs_[Bone] = make(g_worldbone_vs, g_worldbone_ps, "BoneParams", {{"s0", 0}});

    const uint32_t strides[ProgramCount] = {24, 24, 24, 24, 60};
    for (int i = 0; i < ProgramCount; ++i)
        default_pipelines_[i] = pipeline(Program(i), strides[i], true, true, false, false, false);

    world_params_ = gfx::make_uniform_buffer(*device_, sizeof(WorldParamsData));
    headlight_params_ = gfx::make_uniform_buffer(*device_, sizeof(HeadlightParamsData));
    bone_params_ = gfx::make_uniform_buffer(*device_, sizeof(BoneParamsData));

    WorldParamsData wp{};
    wp.uv_shift[3] = 1.0f;
    world_params_->update(0, &wp, sizeof(wp));
    HeadlightParamsData hp{};
    hp.light_color[0] = 0.8f;
    hp.light_color[1] = 0.8f;
    hp.light_color[2] = 0.9f;
    hp.light_color[3] = 0.0f;
    headlight_params_->update(0, &hp, sizeof(hp));
    upload_bone(Mat4::identity(), {0, 0, 0});

    render::TextureDesc rd;
    rd.width = 64;
    rd.height = 1;
    rd.mip_levels = 1;
    rd.format = render::Format::BGRA8;
    ramp_ = device_->create_texture(rd);
    if (!ramp_) throw std::runtime_error("Scheinwerfer-Rampe nicht anlegbar");
    render::TextureData data = ramp_->lock(0);
    if (!data.bits) throw std::runtime_error("Scheinwerfer-Rampe nicht sperrbar");
    std::memcpy(data.bits, ramp_texels.data(), sizeof(ramp_texels));
    ramp_->unlock(0);
}

render::Buffer* WorldShaders::params(Program p) const {
    if (p == Headlight || p == HeadlightReflect) return headlight_params_.get();
    if (p == Bone) return bone_params_.get();
    return world_params_.get();
}

render::Pipeline* WorldShaders::pipeline(Program p, uint32_t stride, bool depth_test, bool depth_write, bool blend,
                                         bool additive, bool alpha_test, render::CullMode cull) {
    render::VertexLayout* layout = nullptr;
    if (stride == 24)
        layout = &layout24_;
    else if (stride == 36)
        layout = &layout36_;
    else if (stride == 60)
        layout = &layout60_;
    else
        throw std::runtime_error("WorldShaders: unbekannter Vertexstride");
    uint64_t key = uint64_t(p);
    key = key * 3 + (stride == 24 ? 0 : stride == 36 ? 1 : 2);
    key = key * 2 + (depth_test ? 1 : 0);
    key = key * 2 + (depth_write ? 1 : 0);
    key = key * 2 + (blend ? 1 : 0);
    key = key * 2 + (additive ? 1 : 0);
    key = key * 2 + (alpha_test ? 1 : 0);
    key = key * 3 + uint64_t(cull);
    auto it = pipelines_.find(key);
    if (it != pipelines_.end()) return it->second.get();
    render::PipelineDesc pd;
    pd.program = programs_[p].get();
    pd.layout = layout;
    pd.depth.test = depth_test;
    pd.depth.write = depth_write;
    pd.depth.func = render::CompareFunc::LessEqual;
    pd.blend.enabled = blend;
    pd.blend.src = render::BlendFactor::SrcAlpha;
    pd.blend.dst = additive ? render::BlendFactor::One : render::BlendFactor::InvSrcAlpha;
    pd.cull = cull;
    pd.alpha_test = alpha_test;
    pd.alpha_func = render::CompareFunc::GreaterEqual;
    pd.alpha_ref = 0xaa / 255.0f;
    auto pipe = device_->create_pipeline(pd);
    render::Pipeline* raw = pipe.get();
    pipelines_.emplace(key, std::move(pipe));
    return raw;
}

void WorldShaders::upload_world(const Mat4& clip, float uv_shift_u, float uv_shift_v) {
    WorldParamsData wp{};
    gfx::upload_mat4_row(wp.clip, clip.m);
    wp.uv_shift[0] = uv_shift_u;
    wp.uv_shift[1] = uv_shift_v;
    wp.uv_shift[2] = 0.0f;
    wp.uv_shift[3] = 0.0f;
    world_params_->update(0, &wp, sizeof(wp));
}

void WorldShaders::upload_headlight(const Mat4& clip, const Mat4& lamp_clip, float uv_shift_u, float uv_shift_v) {
    HeadlightParamsData hp{};
    gfx::upload_mat4_row(hp.clip, clip.m);
    gfx::upload_mat4_row(hp.lamp_clip, lamp_clip.m);
    hp.uv_shift[0] = uv_shift_u;
    hp.uv_shift[1] = uv_shift_v;
    hp.light_color[0] = 0.8f;
    hp.light_color[1] = 0.8f;
    hp.light_color[2] = 0.9f;
    hp.light_color[3] = 0.0f;
    headlight_params_->update(0, &hp, sizeof(hp));
}

void WorldShaders::upload_bone(const Mat4& clip, Vec3 local_eye) {
    BoneParamsData bp{};
    gfx::upload_mat4_row(bp.clip, clip.m);
    bp.local_eye[0] = local_eye.x;
    bp.local_eye[1] = local_eye.y;
    bp.local_eye[2] = local_eye.z;
    bp.local_eye[3] = 1.0f;
    bp.diffuse_min[0] = bp.diffuse_min[1] = bp.diffuse_min[2] = 1.0f;
    bp.diffuse_min[3] = 0.5f;
    bp.light_poly[0][0] = bp.light_poly[0][1] = bp.light_poly[0][2] = bp.light_poly[0][3] = 0.5f;
    const Mat4 ident = Mat4::identity();
    for (int b = 0; b < 16; ++b) gfx::upload_mat4_row(bp.bones[b], ident.m);
    bone_params_->update(0, &bp, sizeof(bp));
}

bool WorldShaders::ensure_reflection_target(render::Device* device) {
    if (reflection_) return true;
    if (reflection_failed_) return false;
    render::TextureDesc cd;
    cd.width = kReflectionWidth;
    cd.height = kReflectionHeight;
    cd.mip_levels = 1;
    cd.format = render::Format::RGBA8;
    cd.render_target = true;
    render::TextureDesc dd;
    dd.width = kReflectionWidth;
    dd.height = kReflectionHeight;
    dd.mip_levels = 1;
    dd.format = render::Format::Depth24Stencil8;
    dd.render_target = true;
    reflection_ = device->create_texture(cd);
    reflection_depth_ = device->create_texture(dd);
    if (!reflection_ || !reflection_depth_) {
        log_line("Straßenspiegelung: Ziel 320 x 240 nicht anlegbar, zeichne ohne");
        release_default_pool();
        reflection_failed_ = true;
        return false;
    }
    reflection_target_ = device->create_render_target(reflection_.get(), 0, reflection_depth_.get());
    if (!reflection_target_) {
        log_line("Straßenspiegelung: Ziel 320 x 240 nicht anlegbar, zeichne ohne");
        release_default_pool();
        reflection_failed_ = true;
        return false;
    }
    return true;
}

void WorldShaders::release_default_pool() {
    reflection_target_.reset();
    reflection_depth_.reset();
    reflection_.reset();
}

}  // namespace nfsu
#endif
