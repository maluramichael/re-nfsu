#pragma once
// Shadow copy of the GL state used by the native renderer. Every change goes through this class:
// it compares with the known state and calls GL only when something really changed. Deleted GL names
// are reported so a reused name is never mistaken for the currently bound object.
#include <array>
#include <cstdint>
#include <map>
#include <memory>

#include "render/gl/gl_api.h"
#include "render/types.h"

namespace nfsu::render::gl {

class GlState {
public:
    static constexpr int kTextureUnits = 16;
    static constexpr int kUniformSlots = 16;

    explicit GlState(std::shared_ptr<GlApi> api);

    void init(bool debug);
    void check(const char* where) const { api_->gl_check(where, debug_); }
    bool debug() const { return debug_; }
    const GlApi& api() const { return *api_; }

    // ---- framebuffer ----
    void bind_draw_fbo(GLuint fbo);
    void bind_read_fbo(GLuint fbo);
    void bind_both_fbo(GLuint fbo);
    GLuint draw_fbo() const { return draw_fbo_; }
    GLuint read_fbo() const { return read_fbo_; }

    // ---- fixed pipeline ----
    void set_viewport(int x, int y, int w, int h);
    void set_scissor(int x, int y, int w, int h);
    void set_scissor_enabled(bool on);
    void set_depth_test(bool on);
    void set_depth_func(GLenum func);
    void set_depth_mask(bool on);
    void set_blend(bool on, GLenum src, GLenum dst);
    void set_blend_color(float r, float g, float b, float a);
    void set_cull(CullMode mode);
    void set_color_mask(bool r, bool g, bool b, bool a);
    void set_clear_color(float r, float g, float b, float a);
    void set_clear_depth(double depth);
    void set_clear_stencil(int stencil);

    // ---- program and resources ----
    void use_program(GLuint program);
    void bind_vao(GLuint vao);
    void bind_buffer(GLenum target, GLuint buffer);
    void active_texture(int unit);
    int active_texture_unit() const { return active_unit_; }
    GLuint texture_binding(int unit, GLenum target) const;
    void bind_texture_unit(int unit, GLenum target, GLuint texture);
    void bind_sampler(int unit, GLuint sampler);
    void bind_uniform_buffer(int slot, GLuint buffer, uint32_t offset, uint32_t size);

    uint64_t buffer_epoch() const { return buffer_epoch_; }
    GLuint current_program() const { return program_; }
    GLuint current_vao() const { return vao_; }
    GLuint array_buffer() const { return array_buffer_; }
    void invalidate_element_buffer() { element_known_ = false; }

    void forget_texture(GLuint id);
    void forget_sampler(GLuint id);
    void forget_program(GLuint id);
    void forget_vao(GLuint id);
    void forget_buffer(GLuint id);
    void forget_fbo(GLuint id);

    enum class Counter : uint8_t {
        Calls,
        StateChanges,
        Framebuffer,
        Pipeline,
        Program,
        Texture,
        Sampler,
        Buffer,
        Draws,
        Count,
    };
    uint64_t count(Counter c) const { return counters_[size_t(c)]; }
    void add(Counter c, uint64_t n = 1) { counters_[size_t(c)] += n; }
    void reset_counters() { counters_.fill(0); }

private:
    struct Unit {
        GLuint tex2d = 0;
        GLuint cube = 0;
        GLuint sampler = 0;
    };
    struct UniformSlot {
        GLuint buffer = 0;
        uint32_t offset = 0;
        uint32_t size = 0;
        bool valid = false;
    };

    void changed(Counter c) {
        ++counters_[size_t(Counter::StateChanges)];
        ++counters_[size_t(c)];
    }
    void call() { ++counters_[size_t(Counter::Calls)]; }

    std::shared_ptr<GlApi> api_;
    bool debug_ = false;

    GLuint draw_fbo_ = 0;
    GLuint read_fbo_ = 0;
    bool draw_fbo_known_ = false;
    bool read_fbo_known_ = false;

    int vp_x_ = 0, vp_y_ = 0, vp_w_ = 0, vp_h_ = 0;
    int sc_x_ = 0, sc_y_ = 0, sc_w_ = 0, sc_h_ = 0;
    bool cap_scissor_ = false;
    bool cap_depth_ = false;
    bool cap_blend_ = false;
    bool cap_cull_ = false;
    GLenum depth_func_ = GL_LESS;
    bool depth_mask_ = true;
    GLenum blend_src_ = GL_ONE;
    GLenum blend_dst_ = GL_ZERO;
    float blend_color_[4] = {0, 0, 0, 0};
    CullMode cull_ = CullMode::None;
    bool color_mask_[4] = {true, true, true, true};
    float clear_color_[4] = {0, 0, 0, 0};
    double clear_depth_ = 1.0;
    int clear_stencil_ = 0;

    GLuint program_ = 0;
    bool program_known_ = false;
    GLuint vao_ = 0;
    bool vao_known_ = false;
    GLuint array_buffer_ = 0;
    GLuint element_buffer_ = 0;
    bool array_known_ = false;
    bool element_known_ = false;
    int active_unit_ = 0;
    std::array<Unit, kTextureUnits> units_{};
    std::array<UniformSlot, kUniformSlots> uniform_slots_{};
    uint64_t buffer_epoch_ = 0;

    std::array<uint64_t, size_t(Counter::Count)> counters_{};
};

}  // namespace nfsu::render::gl
