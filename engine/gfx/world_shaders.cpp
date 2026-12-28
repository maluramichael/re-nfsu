#include "gfx/world_shaders.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>

#include "assets/solid.h"
#include "core/log.h"
#include "gfx/draw_helpers.h"
#include "platform/os.h"
#include "shaders/lampdepth_ps.h"
#include "shaders/lampdepth_vs.h"
#include "shaders/world_ps.h"
#include "shaders/world_vs.h"
#include "shaders/worldbone_ps.h"
#include "shaders/worldbone_vs.h"
#include "shaders/worldheadlight_ps.h"
#include "shaders/worldheadlight_vs.h"
#include "shaders/worldheadlightreflect_ps.h"
#include "shaders/worldheadlightreflect_vs.h"
#include "shaders/worldheadlightreflectshadow_ps.h"
#include "shaders/worldheadlightshadow_ps.h"
#include "shaders/worldreflect_ps.h"
#include "shaders/worldreflect_vs.h"

namespace nfsu {
namespace {

constexpr uint32_t kVec4Bytes = 16;
constexpr uint32_t kMat4Bytes = 64;

// Parameter blocks (std140). The placements come last, so a batch only writes and uploads those it has.
struct WorldParamsData {
    float uv_shift[4];
    float clip[WorldShaders::kInstanceChunk][16];
};
static_assert(sizeof(WorldParamsData) == kVec4Bytes + WorldShaders::kInstanceChunk * kMat4Bytes,
              "std140 WorldTransform layout");

struct HeadlightParamsData {
    float uv_shift[4];
    float light_color[4];
    struct {
        float clip[16];
        float lamp_clip[16];
    } at[WorldShaders::kInstanceChunk];
};
static_assert(sizeof(HeadlightParamsData) == 2 * kVec4Bytes + 2 * WorldShaders::kInstanceChunk * kMat4Bytes,
              "std140 HeadlightTransform layout");

struct BoneParamsData {
    float diffuse_min[4];
    float diffuse_range[4];
    float light_poly[10][4];
    float bones[16][16];
    struct {
        float clip[16];
        float local_eye[4];
    } at[WorldShaders::kInstanceChunk];
};
static_assert(sizeof(BoneParamsData) ==
                  12 * kVec4Bytes + 16 * kMat4Bytes + WorldShaders::kInstanceChunk * (kMat4Bytes + kVec4Bytes),
              "std140 BoneParams layout");

constexpr uint32_t kHeadlightPlacement = 2 * kMat4Bytes;
constexpr uint32_t kBonePlacement = kMat4Bytes + kVec4Bytes;

// The registers the shaders of shaders/world*.hlsl read the blocks from.
std::vector<render::ConstantRange> world_constants() {
    return {{offsetof(WorldParamsData, clip), 0, 4, kMat4Bytes}, {offsetof(WorldParamsData, uv_shift), 4, 1}};
}

std::vector<render::ConstantRange> headlight_constants() {
    constexpr uint32_t kAt = offsetof(HeadlightParamsData, at);
    return {{kAt, 0, 4, kHeadlightPlacement},
            {offsetof(HeadlightParamsData, uv_shift), 4, 1},
            {kAt + kMat4Bytes, 5, 4, kHeadlightPlacement},
            {offsetof(HeadlightParamsData, light_color), 0, 1, 0, render::ShaderStage::Fragment}};
}

std::vector<render::ConstantRange> bone_constants() {
    constexpr uint32_t kAt = offsetof(BoneParamsData, at);
    return {{kAt, 0, 4, kBonePlacement},
            {kAt + kMat4Bytes, 4, 1, kBonePlacement},
            {offsetof(BoneParamsData, light_poly), 5, 10},
            {offsetof(BoneParamsData, diffuse_min), 15, 2},  // with diffuse_range
            {offsetof(BoneParamsData, bones), 17, 64}};
}

constexpr const char* kAttrPosition = "a_position";
constexpr const char* kAttrColor = "a_color0";
constexpr const char* kAttrUv = "a_texcoord0";

render::VertexLayout layout_world() {
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 12, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 16, 2, render::AttributeType::Float, false, 0}},
                                {{0, solid_stride::kWorld}});
}

render::VertexLayout layout_car() {
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 24, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 28, 2, render::AttributeType::Float, false, 0}},
                                {{0, solid_stride::kCar}});
}

render::VertexLayout layout_skinned() {
    return render::VertexLayout({{0, 0, 0, 3, render::AttributeType::Float, false, 0},
                                 {3, 0, 12, 3, render::AttributeType::Float, false, 0},
                                 {4, 0, 24, 4, render::AttributeType::UByteBGRA, true, 0},
                                 {6, 0, 28, 2, render::AttributeType::Float, false, 0},
                                 {1, 0, 36, 3, render::AttributeType::Float, false, 0},
                                 {2, 0, 48, 3, render::AttributeType::Float, false, 0}},
                                {{0, solid_stride::kSkinned}});
}

constexpr std::initializer_list<render::AttributeBinding> kAttributes = {
    {kAttrPosition, 0}, {"a_blendweight", 1}, {"a_blendindices", 2}, {"a_normal", 3}, {kAttrColor, 4}, {kAttrUv, 6}};

// What every block of a program starts with.
HeadlightParamsData headlight_head() {
    HeadlightParamsData hp{};
    hp.light_color[0] = 0.8f;
    hp.light_color[1] = 0.8f;
    hp.light_color[2] = 0.9f;
    return hp;
}

BoneParamsData bone_head() {
    BoneParamsData bp{};
    bp.diffuse_min[0] = bp.diffuse_min[1] = bp.diffuse_min[2] = 1.0f;
    bp.diffuse_min[3] = 0.5f;
    bp.light_poly[0][0] = bp.light_poly[0][1] = bp.light_poly[0][2] = bp.light_poly[0][3] = 0.5f;
    const Mat4 ident = Mat4::identity();
    for (auto& bone : bp.bones) gfx::upload_mat4_row(bone, ident.m);
    return bp;
}

}  // namespace

WorldShaders::WorldShaders(render::Device* device, const std::array<uint32_t, 64>& ramp_texels)
    : device_(device), layout_world_(layout_world()), layout_car_(layout_car()), layout_skinned_(layout_skinned()) {
    const auto start = [this](Program p, const auto& block, size_t head, uint32_t placement) {
        const auto* bytes = reinterpret_cast<const uint8_t*>(&block);
        arenas_[p].head.assign(bytes, bytes + head);
        arenas_[p].block_size = uint32_t(sizeof(block));
        arenas_[p].placement_size = placement;
    };
    start(World, WorldParamsData{}, offsetof(WorldParamsData, clip), kMat4Bytes);
    start(Reflect, WorldParamsData{}, offsetof(WorldParamsData, clip), kMat4Bytes);
    start(LampDepth, WorldParamsData{}, offsetof(WorldParamsData, clip), kMat4Bytes);
    start(Headlight, headlight_head(), offsetof(HeadlightParamsData, at), kHeadlightPlacement);
    start(HeadlightReflect, headlight_head(), offsetof(HeadlightParamsData, at), kHeadlightPlacement);
    start(Bone, bone_head(), offsetof(BoneParamsData, at), kBonePlacement);
    auto make = [&](const render::ShaderCode& vs, const render::ShaderCode& ps,
                    const render::UniformBlockBinding& block, std::initializer_list<render::SamplerBinding> samplers) {
        return gfx::make_program(*device_, vs, ps, {kAttributes, {block}, samplers});
    };
    const render::UniformBlockBinding world = {"WorldTransform", 0, world_constants()};
    programs_[World] = make(g_world_vs, g_world_ps, world, {{"s0", 0}});
    programs_[Reflect] = make(g_worldreflect_vs, g_worldreflect_ps, world, {{"s0", 0}, {"s1", 1}});
    programs_[LampDepth] = make(g_lampdepth_vs, g_lampdepth_ps, world, {{"s0", 0}});
    make_headlight_programs();
    programs_[Bone] = make(g_worldbone_vs, g_worldbone_ps, {"BoneParams", 0, bone_constants()}, {{"s0", 0}});

    world_params_ = gfx::make_uniform_buffer(*device_, sizeof(WorldParamsData));

    render::TextureDesc rd;
    rd.width = 64;
    rd.height = 1;
    rd.mip_levels = 1;
    rd.format = render::Format::BGRA8;
    ramp_ = device_->create_texture(rd);
    if (!ramp_) throw std::runtime_error("Scheinwerfer-Rampe nicht anlegbar");
    const render::TextureData data = ramp_->lock(0);
    if (!data.bits) throw std::runtime_error("Scheinwerfer-Rampe nicht sperrbar");
    std::memcpy(data.bits, ramp_texels.data(), sizeof(ramp_texels));
    ramp_->unlock(0);
}

void WorldShaders::make_headlight_programs() {
    if (LampShadow::supported(*device_)) lamp_shadow_ = std::make_unique<LampShadow>(*device_);
    const bool shadow = lamp_shadow_ != nullptr;
    const render::UniformBlockBinding block = {"HeadlightTransform", 0, headlight_constants()};
    std::vector<render::SamplerBinding> samplers = {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}};
    if (shadow) samplers.push_back({"s4", 4});
    programs_[HeadlightReflect] = gfx::make_program(
        *device_, g_worldheadlightreflect_vs, shadow ? g_worldheadlightreflectshadow_ps : g_worldheadlightreflect_ps,
        {kAttributes, {block}, samplers});
    samplers.pop_back();
    programs_[Headlight] =
        gfx::make_program(*device_, g_worldheadlight_vs, shadow ? g_worldheadlightshadow_ps : g_worldheadlight_ps,
                          {kAttributes, {block}, samplers});
}

render::Pipeline* WorldShaders::pipeline(Program p, uint32_t stride, const GroupState& state) {
    render::VertexLayout* layout = nullptr;
    if (stride == solid_stride::kWorld)
        layout = &layout_world_;
    else if (stride == solid_stride::kCar)
        layout = &layout_car_;
    else if (stride == solid_stride::kSkinned)
        layout = &layout_skinned_;
    else
        throw std::runtime_error("WorldShaders: unbekannter Vertexstride");
    uint64_t key = uint64_t(p);
    key = key * 3 + (stride == solid_stride::kWorld ? 0 : stride == solid_stride::kCar ? 1 : 2);
    key = key * 2 + (state.depth_test ? 1 : 0);
    key = key * 2 + (state.depth_write ? 1 : 0);
    key = key * 2 + (state.blend ? 1 : 0);
    key = key * 2 + (state.additive ? 1 : 0);
    key = key * 2 + (state.alpha_test ? 1 : 0);
    key = key * 3 + uint64_t(state.cull);
    auto it = pipelines_.find(key);
    if (it != pipelines_.end()) return it->second.get();
    render::PipelineDesc pd;
    pd.program = programs_[p].get();
    pd.layout = layout;
    pd.depth.test = state.depth_test;
    pd.depth.write = state.depth_write;
    pd.depth.func = render::CompareFunc::LessEqual;
    pd.blend.enabled = state.blend;
    pd.blend.src = render::BlendFactor::SrcAlpha;
    pd.blend.dst = state.additive ? render::BlendFactor::One : render::BlendFactor::InvSrcAlpha;
    pd.cull = state.cull;
    pd.alpha_test = state.alpha_test;
    pd.alpha_func = render::CompareFunc::GreaterEqual;
    pd.alpha_ref = 0xaa / 255.0f;
    auto pipe = device_->create_pipeline(pd);
    render::Pipeline* raw = pipe.get();
    pipelines_.emplace(key, std::move(pipe));
    return raw;
}

void WorldShaders::upload_world(const Mat4& clip) {
    WorldParamsData wp{};
    gfx::upload_mat4_row(wp.clip[0], clip.m);
    world_params_->update(0, &wp, sizeof(wp));
}

void WorldShaders::arena_reset() {
    for (Arena& arena : arenas_) arena.used = 0;
}

uint32_t WorldShaders::arena_add(Program p, uint32_t count, float uv_shift_u, float uv_shift_v) {
    if (count > kInstanceChunk) throw std::logic_error("WorldShaders: too many placements in one batch");
    Arena& arena = arenas_[p];
    const uint32_t alignment = (std::max)(1u, device_->uniform_buffer_alignment());
    const uint32_t offset = arena.used;
    const uint32_t bytes = uint32_t(arena.head.size()) + count * arena.placement_size;
    arena.used += (bytes + alignment - 1) / alignment * alignment;
    if (arena.bytes.size() < arena.used) arena.bytes.resize(size_t(arena.used) * 2);
    uint8_t* block = arena.bytes.data() + offset;
    std::memcpy(block, arena.head.data(), arena.head.size());
    if (p != Bone) {
        const float shift[2] = {uv_shift_u, uv_shift_v};
        std::memcpy(block, shift, sizeof(shift));
    }
    return offset;
}

float* WorldShaders::placement(Program p, uint32_t offset, uint32_t index) {
    Arena& arena = arenas_[p];
    return reinterpret_cast<float*>(arena.bytes.data() + offset + arena.head.size() +
                                    size_t(index) * arena.placement_size);
}

void WorldShaders::arena_set(Program p, uint32_t offset, uint32_t index, const Mat4& clip) {
    gfx::upload_mat4_row(placement(p, offset, index), clip.m);
}

void WorldShaders::arena_set_lamp(Program p, uint32_t offset, uint32_t index, const Mat4& lamp_clip) {
    gfx::upload_mat4_row(placement(p, offset, index) + 16, lamp_clip.m);
}

void WorldShaders::arena_set_eye(uint32_t offset, uint32_t index, Vec3 local_eye) {
    const float eye[4] = {local_eye.x, local_eye.y, local_eye.z, 1.0f};
    std::memcpy(placement(Bone, offset, index) + 16, eye, sizeof(eye));
}

void WorldShaders::arena_set_skin(uint32_t offset, const SkinParams& skin) {
    BoneParamsData block{};
    static_assert(sizeof(block.light_poly) == sizeof(skin.light.c), "ten coefficients of four channels");
    std::memcpy(block.diffuse_min, skin.diffuse_min, sizeof(block.diffuse_min));
    std::memcpy(block.diffuse_range, skin.diffuse_range, sizeof(block.diffuse_range));
    std::memcpy(block.light_poly, skin.light.c, sizeof(block.light_poly));
    for (size_t i = 0; i < SkinParams::kBones; ++i) gfx::upload_mat4_row(block.bones[i], skin.bones[i]->m);
    std::memcpy(arenas_[Bone].bytes.data() + offset, &block, offsetof(BoneParamsData, at));
}

void WorldShaders::arena_upload(Program p) {
    Arena& arena = arenas_[size_t(p)];
    if (arena.used == 0) return;
    // OpenGL wants the whole block inside the buffer, also for the last batch.
    const uint32_t needed = arena.used + arena.block_size;
    if (!arena.buffer || arena.buffer_capacity < needed) {
        uint32_t capacity = 4096;
        while (capacity < needed) capacity *= 2;
        arena.buffer = device_->create_buffer(
            render::BufferDesc{capacity, render::BufferKind::Uniform, render::BufferUsage::Dynamic, false});
        arena.buffer_capacity = capacity;
    }
    arena.buffer->update(0, arena.bytes.data(), arena.used);
    device_->set_constant_buffer(0, arena.buffer.get(), 0, arena.used);
}

bool WorldShaders::ensure_reflection_target(render::Device* device) {
    if (reflection_) return true;
    if (reflection_failed_) return false;
    const int scale = render::picture_scale(device->look());
    const int width = kReflectionWidth * scale, height = kReflectionHeight * scale;
    reflection_ = device->create_texture(render::target_desc(width, height, render::Format::BGRA8));
    reflection_depth_ = device->create_texture(render::target_desc(width, height, render::Format::Depth24Stencil8));
    if (!reflection_ || !reflection_depth_) {
        log_line("Straßenspiegelung: Ziel %d x %d nicht anlegbar, zeichne ohne", width, height);
        release_reflection_target();
        reflection_failed_ = true;
        return false;
    }
    reflection_target_ = device->create_render_target(reflection_.get(), 0, reflection_depth_.get());
    if (!reflection_target_) {
        log_line("Straßenspiegelung: Ziel %d x %d nicht anlegbar, zeichne ohne", width, height);
        release_reflection_target();
        reflection_failed_ = true;
        return false;
    }
    return true;
}

void WorldShaders::release_reflection_target() {
    reflection_target_.reset();
    reflection_depth_.reset();
    reflection_.reset();
}

}  // namespace nfsu
