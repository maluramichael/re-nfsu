#include "render/gl/gl_state.h"

#include <cstring>

namespace nfsu::render::gl {
namespace {

GLint clamp_int(int v) {
    return static_cast<GLint>(v);
}

}  // namespace

GlState::GlState(std::shared_ptr<GlApi> api) : api_(std::move(api)) {}

void GlState::init(bool debug) {
    debug_ = debug;
    const GlApi& gl = *api_;
    GLint v = 0;
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &v);
    draw_fbo_ = static_cast<GLuint>(v);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &v);
    read_fbo_ = static_cast<GLuint>(v);
    draw_fbo_known_ = read_fbo_known_ = true;

    gl.glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &v);
    array_buffer_ = static_cast<GLuint>(v);
    gl.glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &v);
    element_buffer_ = static_cast<GLuint>(v);
    array_known_ = element_known_ = true;

    gl.glGetIntegerv(GL_CURRENT_PROGRAM, &v);
    program_ = static_cast<GLuint>(v);
    program_known_ = true;

    gl.glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &v);
    vao_ = static_cast<GLuint>(v);
    vao_known_ = true;

    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &v);
    active_unit_ = static_cast<int>(v) - static_cast<int>(GL_TEXTURE0);
    if (active_unit_ < 0 || active_unit_ >= kTextureUnits) active_unit_ = 0;
    for (int u = 0; u < kTextureUnits; ++u) {
        gl.glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(u));
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &v);
        units_[size_t(u)].tex2d = static_cast<GLuint>(v);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &v);
        units_[size_t(u)].cube = static_cast<GLuint>(v);
    }
    gl.glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(active_unit_));
    gl.glViewport(0, 0, 1, 1);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDepthFunc(GL_LESS);
    gl.glDepthMask(GL_TRUE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glFrontFace(GL_CCW);
}

void GlState::bind_draw_fbo(GLuint fbo) {
    if (draw_fbo_known_ && draw_fbo_ == fbo) return;
    call();
    api_->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    draw_fbo_ = fbo;
    draw_fbo_known_ = true;
    changed(Counter::Framebuffer);
}

void GlState::bind_read_fbo(GLuint fbo) {
    if (read_fbo_known_ && read_fbo_ == fbo) return;
    call();
    api_->glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    read_fbo_ = fbo;
    read_fbo_known_ = true;
}

void GlState::bind_both_fbo(GLuint fbo) {
    if (draw_fbo_known_ && read_fbo_known_ && draw_fbo_ == fbo && read_fbo_ == fbo) return;
    call();
    api_->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    draw_fbo_ = fbo;
    read_fbo_ = fbo;
    draw_fbo_known_ = true;
    read_fbo_known_ = true;
    changed(Counter::Framebuffer);
}

void GlState::set_viewport(int x, int y, int w, int h) {
    if (vp_x_ == x && vp_y_ == y && vp_w_ == w && vp_h_ == h) return;
    call();
    api_->glViewport(clamp_int(x), clamp_int(y), clamp_int(w), clamp_int(h));
    vp_x_ = x;
    vp_y_ = y;
    vp_w_ = w;
    vp_h_ = h;
    changed(Counter::Pipeline);
}

void GlState::set_scissor(int x, int y, int w, int h) {
    if (sc_x_ == x && sc_y_ == y && sc_w_ == w && sc_h_ == h) return;
    call();
    api_->glScissor(clamp_int(x), clamp_int(y), clamp_int(w), clamp_int(h));
    sc_x_ = x;
    sc_y_ = y;
    sc_w_ = w;
    sc_h_ = h;
    changed(Counter::Pipeline);
}

void GlState::set_scissor_enabled(bool on) {
    if (cap_scissor_ == on) return;
    call();
    if (on)
        api_->glEnable(GL_SCISSOR_TEST);
    else
        api_->glDisable(GL_SCISSOR_TEST);
    cap_scissor_ = on;
    changed(Counter::Pipeline);
}

void GlState::set_depth_test(bool on) {
    if (cap_depth_ == on) return;
    call();
    if (on)
        api_->glEnable(GL_DEPTH_TEST);
    else
        api_->glDisable(GL_DEPTH_TEST);
    cap_depth_ = on;
    changed(Counter::Pipeline);
}

void GlState::set_depth_func(GLenum func) {
    if (depth_func_ == func) return;
    call();
    api_->glDepthFunc(func);
    depth_func_ = func;
    changed(Counter::Pipeline);
}

void GlState::set_depth_mask(bool on) {
    if (depth_mask_ == on) return;
    call();
    api_->glDepthMask(on ? GL_TRUE : GL_FALSE);
    depth_mask_ = on;
    changed(Counter::Pipeline);
}

void GlState::set_blend(bool on, GLenum src, GLenum dst) {
    if (cap_blend_ != on) {
        call();
        if (on)
            api_->glEnable(GL_BLEND);
        else
            api_->glDisable(GL_BLEND);
        cap_blend_ = on;
        changed(Counter::Pipeline);
    }
    if (on && (blend_src_ != src || blend_dst_ != dst)) {
        call();
        api_->glBlendFunc(src, dst);
        blend_src_ = src;
        blend_dst_ = dst;
        changed(Counter::Pipeline);
    }
}

void GlState::set_blend_color(float r, float g, float b, float a) {
    if (blend_color_[0] == r && blend_color_[1] == g && blend_color_[2] == b && blend_color_[3] == a) return;
    call();
    api_->glBlendColor(r, g, b, a);
    blend_color_[0] = r;
    blend_color_[1] = g;
    blend_color_[2] = b;
    blend_color_[3] = a;
    changed(Counter::Pipeline);
}

void GlState::set_cull(CullMode mode) {
    if (cull_ != mode) {
        call();
        if (mode == CullMode::None)
            api_->glDisable(GL_CULL_FACE);
        else
            api_->glEnable(GL_CULL_FACE);
        cull_ = mode;
        changed(Counter::Pipeline);
    }
    if (mode == CullMode::Back) {
        api_->glCullFace(GL_BACK);
    } else if (mode == CullMode::Front) {
        api_->glCullFace(GL_FRONT);
    }
}

void GlState::set_color_mask(bool r, bool g, bool b, bool a) {
    if (color_mask_[0] == r && color_mask_[1] == g && color_mask_[2] == b && color_mask_[3] == a) return;
    call();
    api_->glColorMask(r ? GL_TRUE : GL_FALSE, g ? GL_TRUE : GL_FALSE, b ? GL_TRUE : GL_FALSE, a ? GL_TRUE : GL_FALSE);
    color_mask_[0] = r;
    color_mask_[1] = g;
    color_mask_[2] = b;
    color_mask_[3] = a;
    changed(Counter::Pipeline);
}

void GlState::set_clear_color(float r, float g, float b, float a) {
    if (clear_color_[0] == r && clear_color_[1] == g && clear_color_[2] == b && clear_color_[3] == a) return;
    call();
    api_->glClearColor(r, g, b, a);
    clear_color_[0] = r;
    clear_color_[1] = g;
    clear_color_[2] = b;
    clear_color_[3] = a;
}

void GlState::set_clear_depth(double depth) {
    if (clear_depth_ == depth) return;
    call();
    api_->glClearDepth(depth);
    clear_depth_ = depth;
}

void GlState::set_clear_stencil(int stencil) {
    if (clear_stencil_ == stencil) return;
    call();
    api_->glClearStencil(stencil);
    clear_stencil_ = stencil;
}

void GlState::use_program(GLuint program) {
    if (program_known_ && program_ == program) return;
    call();
    api_->glUseProgram(program);
    program_ = program;
    program_known_ = true;
    changed(Counter::Program);
}

void GlState::bind_vao(GLuint vao) {
    if (vao_known_ && vao_ == vao) return;
    call();
    api_->glBindVertexArray(vao);
    vao_ = vao;
    vao_known_ = true;
    element_known_ = false;
    changed(Counter::Buffer);
}

void GlState::bind_buffer(GLenum target, GLuint buffer) {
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
    } else {
        call();
        api_->glBindBuffer(target, buffer);
    }
    changed(Counter::Buffer);
}

void GlState::active_texture(int unit) {
    if (unit == active_unit_) return;
    call();
    api_->glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    active_unit_ = unit;
    changed(Counter::Texture);
}

GLuint GlState::texture_binding(int unit, GLenum target) const {
    if (unit < 0 || unit >= kTextureUnits) return 0;
    return target == GL_TEXTURE_CUBE_MAP ? units_[size_t(unit)].cube : units_[size_t(unit)].tex2d;
}

void GlState::bind_texture_unit(int unit, GLenum target, GLuint texture) {
    if (unit < 0 || unit >= kTextureUnits) return;
    active_texture(unit);
    Unit& u = units_[size_t(unit)];
    GLuint& slot = target == GL_TEXTURE_CUBE_MAP ? u.cube : u.tex2d;
    if (slot == texture) return;
    call();
    api_->glBindTexture(target, texture);
    slot = texture;
    changed(Counter::Texture);
}

void GlState::bind_sampler(int unit, GLuint sampler) {
    if (unit < 0 || unit >= kTextureUnits) return;
    Unit& u = units_[size_t(unit)];
    if (u.sampler == sampler) return;
    call();
    api_->glBindSampler(static_cast<GLuint>(unit), sampler);
    u.sampler = sampler;
    changed(Counter::Sampler);
}

void GlState::bind_uniform_buffer(int slot, GLuint buffer, uint32_t offset, uint32_t size) {
    if (slot < 0 || slot >= kUniformSlots) return;
    UniformSlot& s = uniform_slots_[size_t(slot)];
    if (s.valid && s.buffer == buffer && s.offset == offset && s.size == size) return;
    call();
    if (offset == 0 && size == 0)
        api_->glBindBufferBase(GL_UNIFORM_BUFFER, static_cast<GLuint>(slot), buffer);
    else
        api_->glBindBufferRange(GL_UNIFORM_BUFFER, static_cast<GLuint>(slot), buffer, static_cast<GLintptr>(offset),
                                static_cast<GLsizeiptr>(size));
    s.buffer = buffer;
    s.offset = offset;
    s.size = size;
    s.valid = true;
    changed(Counter::Buffer);
}

void GlState::forget_texture(GLuint id) {
    for (Unit& u : units_) {
        if (u.tex2d == id) u.tex2d = 0;
        if (u.cube == id) u.cube = 0;
    }
}

void GlState::forget_sampler(GLuint id) {
    for (Unit& u : units_)
        if (u.sampler == id) u.sampler = 0;
}

void GlState::forget_program(GLuint id) {
    if (program_ == id) {
        program_ = 0;
        program_known_ = false;
    }
}

void GlState::forget_vao(GLuint id) {
    if (vao_ == id) {
        vao_ = 0;
        vao_known_ = false;
    }
}

void GlState::forget_buffer(GLuint id) {
    if (array_buffer_ == id) array_buffer_ = 0;
    if (element_buffer_ == id) element_buffer_ = 0;
    for (UniformSlot& s : uniform_slots_)
        if (s.valid && s.buffer == id) s.valid = false;
    ++buffer_epoch_;
}

void GlState::forget_fbo(GLuint id) {
    if (draw_fbo_ == id) {
        draw_fbo_ = 0;
        draw_fbo_known_ = false;
    }
    if (read_fbo_ == id) {
        read_fbo_ = 0;
        read_fbo_known_ = false;
    }
}

}  // namespace nfsu::render::gl
