#pragma once
// World shaders with their parameter buffers and the target of the road reflection.
#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "core/math.h"
#include "gfx/car_lighting.h"
#include "gfx/lamp_shadow.h"
#include "render/device.h"

namespace nfsu {

// One draw call of a figure with bones (worldbone): material, light in the space of the figure and the bones its
// vertices count.
struct SkinParams {
    static constexpr size_t kBones = 16;
    float diffuse_min[4] = {1, 1, 1, 0.5f};
    float diffuse_range[4] = {};
    HarmonicCoeffs light;
    std::array<const Mat4*, kBones> bones{};
};

// The programs, their parameter buffers, the 64 x 1 headlight ramp texture and the 320 x 240 reflection target.
// Pipelines are created on demand from the program, vertex stride and pass state.
class WorldShaders {
public:
    WorldShaders(render::Device* device, const std::array<uint32_t, 64>& ramp_texels);

    enum Program { World, Reflect, Headlight, HeadlightReflect, Bone, LampDepth, ProgramCount };
    static constexpr int kReflectionWidth = 0x140, kReflectionHeight = 0xf0;  // of the original look
    // Up to this many placements share one parameter block and one instanced draw call (32 measured no faster). Keep
    // the array sizes in shaders/gl/world*.glsl in sync with this value.
    static constexpr uint32_t kInstanceChunk = 8;

    render::Texture* headlight_ramp() const { return ramp_.get(); }

    struct GroupState {
        bool depth_test = true;
        bool depth_write = true;
        bool blend = false;
        bool additive = false;
        bool alpha_test = false;
        render::CullMode cull = render::CullMode::None;
    };
    // Returns a cached pipeline for the program, vertex stride (24, 36 or 60) and draw state.
    render::Pipeline* pipeline(Program p, uint32_t stride, const GroupState& state);

    // Parameters of program World for a single thing outside of a batch.
    void upload_world(const Mat4& clip);
    render::Buffer* world_params() const { return world_params_.get(); }

    // Per-pass arena: the parameters of all batches of a program lie one after the other in one buffer. It is uploaded
    // once and bound per draw with bind_uniform_range.
    void arena_reset();
    // Room for a batch of count placements. Returns where it starts.
    uint32_t arena_add(Program p, uint32_t count, float uv_shift_u, float uv_shift_v);
    void arena_set(Program p, uint32_t offset, uint32_t index, const Mat4& clip);
    void arena_set_lamp(Program p, uint32_t offset, uint32_t index, const Mat4& lamp_clip);  // headlight programs
    void arena_set_eye(uint32_t offset, uint32_t index, Vec3 local_eye);                     // program Bone
    void arena_set_skin(uint32_t offset, const SkinParams& skin);                            // program Bone
    void arena_upload(Program p);
    render::Buffer* arena_buffer(Program p) const { return arenas_[p].buffer.get(); }
    uint32_t arena_block_size(Program p) const { return arenas_[p].block_size; }
    uint32_t arena_used(Program p) const { return arenas_[p].used; }

    const LampShadow* lamp_shadow() const { return lamp_shadow_.get(); }  // null: headlights without shadows

    bool ensure_reflection_target(render::Device* device);
    render::Texture* reflection_texture() const { return reflection_.get(); }
    render::RenderTarget* reflection_target() const {
        return reflection_target_.get();
    }  // binding it sets the viewport

private:
    void make_headlight_programs();
    void release_reflection_target();
    float* placement(Program p, uint32_t offset, uint32_t index);

    render::Device* device_ = nullptr;
    std::unique_ptr<render::Program> programs_[ProgramCount];
    std::unique_ptr<render::Buffer> world_params_;
    struct Arena {
        std::vector<uint8_t> bytes;
        uint32_t used = 0;
        std::vector<uint8_t> head;    // what every block starts with
        uint32_t placement_size = 0;  // bytes
        uint32_t block_size = 0;      // with all kInstanceChunk placements
        std::unique_ptr<render::Buffer> buffer;
        uint32_t buffer_capacity = 0;
    };
    std::array<Arena, ProgramCount> arenas_;
    std::unique_ptr<render::Texture> ramp_;
    std::unique_ptr<LampShadow> lamp_shadow_;
    std::unique_ptr<render::Texture> reflection_;
    std::unique_ptr<render::Texture> reflection_depth_;
    std::unique_ptr<render::RenderTarget> reflection_target_;
    render::VertexLayout layout_world_, layout_car_, layout_skinned_;
    std::unordered_map<uint64_t, std::unique_ptr<render::Pipeline>> pipelines_;
    bool reflection_failed_ = false;
};
}  // namespace nfsu
