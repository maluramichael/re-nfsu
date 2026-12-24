#pragma once
// Shadow copy of the GL state used by the native renderer. Every change goes through this class:
// it compares with the known state and calls GL only when something really changed. Deleted GL names
// are reported so a reused name is never mistaken for the currently bound object.
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_set>
#include <utility>

#include "render/gl/gl_api.h"
#include "render/types.h"

namespace nfsu::render::gl {

class GlResourceObserver {
public:
    virtual ~GlResourceObserver() = default;
    virtual void resource_destroyed(const void* resource) = 0;
};

class GlState {
public:
    static constexpr int kTextureUnits = 16;
    static constexpr int kUniformSlots = 16;

    explicit GlState(std::shared_ptr<GlApi> api);

    void init(bool debug);
    void check(const char* where) const {
        if (debug_) api_->gl_check(where, true);
    }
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
    void use_program(GLuint program) {
        if (program_known_ && program_ == program) return;
        call();
        api_->glUseProgram(program);
        program_ = program;
        program_known_ = true;
        changed(Counter::Program);
    }
    void bind_vao(GLuint vao) {
        if (vao_known_ && vao_ == vao) return;
        call();
        api_->glBindVertexArray(vao);
        vao_ = vao;
        vao_known_ = true;
        element_known_ = false;
        ++counters_[size_t(Counter::VaoBinds)];
        changed(Counter::Buffer);
    }
    void bind_buffer(GLenum target, GLuint buffer) {
        if (target == GL_ARRAY_BUFFER) {
            if (array_known_ && array_buffer_ == buffer) return;
            call();
            api_->glBindBuffer(target, buffer);
            array_buffer_ = buffer;
            array_known_ = true;
        } else if (target == GL_ELEMENT_ARRAY_BUFFER) {
            if (element_known_ && element_buffer_ == buffer) return;
            call();
            api_->glBindBuffer(target, buffer);
            element_buffer_ = buffer;
            element_known_ = true;
        } else if (target == GL_UNIFORM_BUFFER) {
            if (uniform_known_ && uniform_buffer_ == buffer) return;
            call();
            api_->glBindBuffer(target, buffer);
            uniform_buffer_ = buffer;
            uniform_known_ = true;
        } else {
            call();
            api_->glBindBuffer(target, buffer);
        }
        changed(Counter::Buffer);
    }
    void active_texture(int unit) {
        if (unit == active_unit_) return;
        call();
        api_->glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
        active_unit_ = unit;
        changed(Counter::Texture);
    }
    int active_texture_unit() const { return active_unit_; }
    GLuint texture_binding(int unit, GLenum target) const {
        if (unit < 0 || unit >= kTextureUnits) return 0;
        return target == GL_TEXTURE_CUBE_MAP ? units_[size_t(unit)].cube : units_[size_t(unit)].tex2d;
    }
    void bind_texture_unit(int unit, GLenum target, GLuint texture) {
        if (unit < 0 || unit >= kTextureUnits) return;
        Unit& u = units_[size_t(unit)];
        GLuint& slot = target == GL_TEXTURE_CUBE_MAP ? u.cube : u.tex2d;
        if (slot == texture) return;
        active_texture(unit);
        call();
        api_->glBindTexture(target, texture);
        slot = texture;
        changed(Counter::Texture);
    }
    void bind_sampler(int unit, GLuint sampler) {
        if (unit < 0 || unit >= kTextureUnits) return;
        Unit& u = units_[size_t(unit)];
        if (u.sampler == sampler) return;
        call();
        api_->glBindSampler(static_cast<GLuint>(unit), sampler);
        u.sampler = sampler;
        changed(Counter::Sampler);
    }
    void bind_uniform_buffer(int slot, GLuint buffer, uint32_t offset, uint32_t size) {
        if (slot < 0 || slot >= kUniformSlots) return;
        UniformSlot& s = uniform_slots_[size_t(slot)];
        if (s.valid && s.buffer == buffer && s.offset == offset && s.size == size) return;
        call();
        if (offset == 0 && size == 0)
            api_->glBindBufferBase(GL_UNIFORM_BUFFER, static_cast<GLuint>(slot), buffer);
        else
            api_->glBindBufferRange(GL_UNIFORM_BUFFER, static_cast<GLuint>(slot), buffer, static_cast<GLintptr>(offset),
                                    static_cast<GLsizeiptr>(size));
        // BindBufferBase/Range also change the generic GL_UNIFORM_BUFFER binding point.
        uniform_buffer_ = buffer;
        uniform_known_ = true;
        s.buffer = buffer;
        s.offset = offset;
        s.size = size;
        s.valid = true;
        changed(Counter::Buffer);
    }

    uint64_t buffer_epoch() const { return buffer_epoch_; }
    uint64_t texture_epoch() const { return texture_epoch_; }
    GLuint current_program() const { return program_; }
    GLuint current_vao() const { return vao_; }
    GLuint array_buffer() const { return array_buffer_; }
    void invalidate_element_buffer() { element_known_ = false; }
    void adopt_element_buffer(GLuint buffer) {
        element_buffer_ = buffer;
        element_known_ = true;
    }

    void note_uniform_update() { uniform_dirty_ = true; }
    bool uniform_dirty() const { return uniform_dirty_; }
    void clear_uniform_dirty() { uniform_dirty_ = false; }

    void forget_texture(GLuint id);
    void forget_sampler(GLuint id);
    void forget_program(GLuint id);
    void forget_vao(GLuint id);
    void forget_buffer(GLuint id);
    void forget_fbo(GLuint id);

    // Resource lifetimes: the device keeps raw pointers in its binding shadow and state snapshots.
    // Resource classes derive from GlLiveResource so registration and unregistration are automatic.
    void set_resource_observer(GlResourceObserver* observer) { observer_ = observer; }
    void register_resource(const void* resource) { live_resources_.insert(resource); }
    void unregister_resource(const void* resource) {
        if (live_resources_.erase(resource) != 0 && observer_) observer_->resource_destroyed(resource);
    }
    bool resource_alive(const void* resource) const {
        return resource && live_resources_.find(resource) != live_resources_.end();
    }

    enum class Counter : uint8_t {
        Calls,
        StateChanges,
        Framebuffer,
        Pipeline,
        PipelineBinds,
        VaoBinds,
        Program,
        Texture,
        Sampler,
        Buffer,
        Draws,
        IndexedDraws,
        ImmediateDraws,
        VertexLayouts,
        VertexAttribs,
        UboUpdates,
        UboBytes,
        Count,
    };
    uint64_t count(Counter c) const { return counters_[size_t(c)]; }
    void add(Counter c, uint64_t n = 1) { counters_[size_t(c)] += n; }
    void note_call(uint64_t n = 1) { counters_[size_t(Counter::Calls)] += n; }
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
    GLuint uniform_buffer_ = 0;
    bool array_known_ = false;
    bool element_known_ = false;
    bool uniform_known_ = false;
    int active_unit_ = 0;
    std::array<Unit, kTextureUnits> units_{};
    std::array<UniformSlot, kUniformSlots> uniform_slots_{};
    uint64_t buffer_epoch_ = 0;
    uint64_t texture_epoch_ = 0;
    bool uniform_dirty_ = true;

    GlResourceObserver* observer_ = nullptr;
    std::unordered_set<const void*> live_resources_;

    std::array<uint64_t, size_t(Counter::Count)> counters_{};
};

// Base for GL resource implementations that can be referenced by the device's binding shadow or a
// state snapshot. The resource is registered for its whole lifetime and unregistered before memory
// is released, so the observer can drop cached pointers before they dangle.
class GlLiveResource {
public:
    explicit GlLiveResource(std::shared_ptr<GlState> state) : state_(std::move(state)) {}
    ~GlLiveResource() {
        if (key_) state_->unregister_resource(key_);
    }
    GlLiveResource(const GlLiveResource&) = delete;
    GlLiveResource& operator=(const GlLiveResource&) = delete;

protected:
    // The device caches and snapshots resources through their public interface pointers. Register that
    // pointer, not the offset GlLiveResource subobject of a multiply inherited implementation.
    void track_live(const void* key) {
        key_ = key;
        state_->register_resource(key_);
    }
    std::shared_ptr<GlState> state_;

private:
    const void* key_ = nullptr;
};

}  // namespace nfsu::render::gl
