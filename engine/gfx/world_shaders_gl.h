#pragma once
// Native OpenGL world shaders and their per-device parameter buffers and reflection target.
#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "core/math.h"
#include "render/device.h"

namespace nfsu {

// Native counterpart of the Windows WorldShaders: five GL programs (world, worldreflect, worldheadlight,
// worldheadlightreflect, worldbone), their parameter buffers, the 64 x 1 headlight ramp texture and the
// 320 x 240 reflection target. Pipelines are created on demand from the program, vertex stride and pass state.
class WorldShadersGl {
public:
    WorldShadersGl(render::Device* device, const std::array<uint32_t, 64>& ramp_texels);

    enum Program { World, Reflect, Headlight, HeadlightReflect, Bone, ProgramCount };
    static constexpr int kReflectionWidth = 0x140, kReflectionHeight = 0xf0;
    // Up to this many placements share one parameter buffer and instanced draw call. Each batch uploads
    // the whole parameter block, so larger chunks increase the per-draw upload more than they save in
    // draw calls (chunk 32 measured slower on the NVIDIA test system). Keep the array sizes in
    // shaders/gl/world*.glsl in sync with this value.
    static constexpr uint32_t kInstanceChunk = 8;

    render::Program* program(Program p) const { return programs_[p].get(); }
    render::Buffer* params(Program p) const;
    render::Texture* headlight_ramp() const { return ramp_.get(); }

    struct DrawState {
        bool depth_test = true;
        bool depth_write = true;
        bool blend = false;
        bool additive = false;
        bool alpha_test = false;
        render::CullMode cull = render::CullMode::None;
    };
    // Returns a cached pipeline for the program, vertex stride (24, 36 or 60) and draw state.
    render::Pipeline* pipeline(Program p, uint32_t stride, const DrawState& state);

    void upload_world_batch(const Mat4* clips, uint32_t count, float uv_shift_u, float uv_shift_v);
    void upload_headlight_batch(const Mat4* clips, const Mat4* lamp_clips, uint32_t count, float uv_shift_u,
                                float uv_shift_v);
    void upload_bone_batch(const Mat4* clips, const Vec3* local_eyes, uint32_t count);

    // Per-pass arena: all batch blocks for one program are staged into one CPU buffer, uploaded once,
    // and bound per draw with bind_uniform_range.
    void arena_reset();
    uint32_t arena_add_world(Program p, const Mat4* clips, uint32_t count, float uv_shift_u, float uv_shift_v);
    uint32_t arena_add_headlight(Program p, const Mat4* clips, const Mat4* lamp_clips, uint32_t count, float uv_shift_u,
                                 float uv_shift_v);
    uint32_t arena_add_bone(Program p, const Mat4* clips, const Vec3* local_eyes, uint32_t count);
    void arena_upload(Program p);
    render::Buffer* arena_buffer(Program p) const { return arenas_[p].buffer.get(); }
    uint32_t arena_block_size(Program p) const { return arenas_[p].block_size; }
    uint32_t arena_used(Program p) const { return arenas_[p].used; }

    bool ensure_reflection_target(render::Device* device);
    render::Texture* reflection_texture() const { return reflection_.get(); }
    render::RenderTarget* reflection_target() const { return reflection_target_.get(); }
    void release_default_pool();

private:
    struct Pipelines {
        std::unique_ptr<render::Pipeline> default_pipeline;
    };
    render::Device* device_ = nullptr;
    std::unique_ptr<render::Program> programs_[ProgramCount];
    render::Pipeline* default_pipelines_[ProgramCount] = {};
    std::unique_ptr<render::Buffer> world_params_;
    std::unique_ptr<render::Buffer> headlight_params_;
    std::unique_ptr<render::Buffer> bone_params_;
    struct Arena {
        std::vector<uint8_t> bytes;
        uint32_t used = 0;
        uint32_t block_size = 0;
        uint32_t stride = 0;
        std::unique_ptr<render::Buffer> buffer;
        uint32_t buffer_capacity = 0;
    };
    std::array<Arena, ProgramCount> arenas_;
    std::unique_ptr<render::Texture> ramp_;
    std::unique_ptr<render::Texture> reflection_;
    std::unique_ptr<render::Texture> reflection_depth_;
    std::unique_ptr<render::RenderTarget> reflection_target_;
    render::VertexLayout layout_world_, layout_car_, layout_skinned_;
    std::unordered_map<uint64_t, std::unique_ptr<render::Pipeline>> pipelines_;
    bool reflection_failed_ = false;
};
}  // namespace nfsu
