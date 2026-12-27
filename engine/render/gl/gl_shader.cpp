#include "render/gl/gl_resources.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/log.h"
#include "platform/os.h"
#include "shaders/prelude_ps.h"
#include "shaders/prelude_vs.h"

namespace nfsu::render::gl {
namespace {

constexpr GLuint kInvalidIndex = 0xFFFFFFFFu;

std::string build_source(ShaderStage stage, const char* source) {
    std::string out = "#version 330 core\n";
    out += reinterpret_cast<const char*>(stage == ShaderStage::Vertex ? g_prelude_vs : g_prelude_ps);
    out += "\n#line 1\n";
    out += source ? source : "";
    out += "\n";
    return out;
}

std::string shader_log(const GlState& state, GLuint id) {
    const GlApi& gl = state.api();
    GLint len = 0;
    gl.glGetShaderiv(id, GL_INFO_LOG_LENGTH, &len);
    if (len <= 1) return {};
    std::vector<GLchar> buf(size_t(len), 0);
    GLsizei got = 0;
    gl.glGetShaderInfoLog(id, len, &got, buf.data());
    return std::string(buf.data(), size_t(got > 0 ? got : 0));
}

std::string program_log(const GlState& state, GLuint id) {
    const GlApi& gl = state.api();
    GLint len = 0;
    gl.glGetProgramiv(id, GL_INFO_LOG_LENGTH, &len);
    if (len <= 1) return {};
    std::vector<GLchar> buf(size_t(len), 0);
    GLsizei got = 0;
    gl.glGetProgramInfoLog(id, len, &got, buf.data());
    return std::string(buf.data(), size_t(got > 0 ? got : 0));
}

}  // namespace

GlShader::GlShader(ShaderStage stage, const char* source, const std::shared_ptr<GlState>& state)
    : state_(state), stage_(stage) {
    const GlApi& gl = state_->api();
    id_ = gl.glCreateShader(stage == ShaderStage::Vertex ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
    if (!id_) throw std::runtime_error("Shader-Objekt nicht anlegbar");
    const std::string text = build_source(stage, source);
    const char* ptr = text.c_str();
    const GLint len = GLint(text.size());
    gl.glShaderSource(id_, 1, &ptr, &len);
    gl.glCompileShader(id_);
    GLint ok = 0;
    gl.glGetShaderiv(id_, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        const std::string log = shader_log(*state_, id_);
        log_line("Shader (%s) nicht uebersetzt:\n%s", stage == ShaderStage::Vertex ? "VS" : "FS", log.c_str());
        gl.glDeleteShader(id_);
        id_ = 0;
        throw std::runtime_error("GLSL-Shader nicht uebersetzt");
    }
    state_->check("CompileShader");
}

GlShader::~GlShader() {
    if (id_) state_->api().glDeleteShader(id_);
}

GlProgram::GlProgram(const ProgramDesc& desc, const std::shared_ptr<GlState>& state) : state_(state) {
    if (!desc.vertex || !desc.fragment) throw std::runtime_error("Programm ohne Vertex- oder Pixelshader");
    auto* vs = dynamic_cast<GlShader*>(desc.vertex);
    auto* fs = dynamic_cast<GlShader*>(desc.fragment);
    if (!vs || vs->stage() != ShaderStage::Vertex || !fs || fs->stage() != ShaderStage::Fragment)
        throw std::runtime_error("Programm mit falscher Shaderstufe");
    const GlApi& gl = state_->api();
    id_ = gl.glCreateProgram();
    if (!id_) throw std::runtime_error("Programm-Objekt nicht anlegbar");
    gl.glAttachShader(id_, vs->id());
    gl.glAttachShader(id_, fs->id());
    for (const AttributeBinding& a : desc.attributes) {
        if (!a.name) continue;
        gl.glBindAttribLocation(id_, a.location, a.name);
    }
    gl.glLinkProgram(id_);
    GLint ok = 0;
    gl.glGetProgramiv(id_, GL_LINK_STATUS, &ok);
    if (!ok) {
        const std::string log = program_log(*state_, id_);
        log_line("Shader-Programm nicht gelinkt:\n%s", log.c_str());
        state_->check("LinkProgram");
        gl.glDeleteProgram(id_);
        id_ = 0;
        throw std::runtime_error("GLSL-Programm nicht gelinkt");
    }
    for (const UniformBlockBinding& b : desc.uniform_blocks) {
        if (!b.name) continue;
        const GLuint idx = gl.glGetUniformBlockIndex(id_, b.name);
        if (idx != kInvalidIndex) gl.glUniformBlockBinding(id_, idx, b.binding);
    }
    // Builtin shader state (viewport, alpha test) uses plain uniforms cached per program, so changing
    // state or switching programs never needs a uniform-buffer upload.
    builtin_viewport_ = gl.glGetUniformLocation(id_, "render_viewport");
    builtin_inv_viewport_ = gl.glGetUniformLocation(id_, "render_inv_viewport");
    builtin_alpha_enabled_ = gl.glGetUniformLocation(id_, "render_alpha_enabled");
    builtin_alpha_func_ = gl.glGetUniformLocation(id_, "render_alpha_func");
    builtin_alpha_ref_ = gl.glGetUniformLocation(id_, "render_alpha_ref");
    if (!desc.samplers.empty()) {
        const GLuint prev = state_->current_program();
        state_->use_program(id_);
        for (const SamplerBinding& s : desc.samplers) {
            if (!s.name) continue;
            const GLint loc = gl.glGetUniformLocation(id_, s.name);
            if (loc >= 0) gl.glUniform1i(loc, GLint(s.unit));
        }
        state_->use_program(prev);
    }
    state_->check("LinkProgram");
}

GlProgram::~GlProgram() {
    if (id_) {
        state_->forget_program(id_);
        state_->api().glDeleteProgram(id_);
    }
}

void GlProgram::sync_builtin(const BuiltinState& wanted) {
    // The generation only changes with the viewport or the alpha test, so an unchanged frame state costs one integer
    // compare per draw.
    const BuiltinState& synced = builtin_synced_;
    if (builtin_valid_ && synced.generation == wanted.generation) return;
    const bool viewport_changed =
        !builtin_valid_ || !std::equal(std::begin(wanted.viewport), std::end(wanted.viewport), synced.viewport);
    const bool inv_changed = !builtin_valid_ || !std::equal(std::begin(wanted.inv_viewport),
                                                            std::end(wanted.inv_viewport), synced.inv_viewport);
    const bool alpha_changed = !builtin_valid_ || wanted.alpha_enabled != synced.alpha_enabled ||
                               wanted.alpha_func != synced.alpha_func || wanted.alpha_ref != synced.alpha_ref;
    if (!viewport_changed && !inv_changed && !alpha_changed) return;
    const GlApi& gl = state_->api();
    if (viewport_changed && builtin_viewport_ >= 0) {
        state_->note_call();
        gl.glUniform4fv(builtin_viewport_, 1, wanted.viewport);
    }
    if (inv_changed && builtin_inv_viewport_ >= 0) {
        state_->note_call();
        gl.glUniform2f(builtin_inv_viewport_, wanted.inv_viewport[0], wanted.inv_viewport[1]);
    }
    if (alpha_changed) {
        const auto set_int = [&](GLint location, int value) {
            if (location < 0) return;
            state_->note_call();
            gl.glUniform1i(location, value);
        };
        set_int(builtin_alpha_enabled_, wanted.alpha_enabled);
        set_int(builtin_alpha_func_, wanted.alpha_func);
        set_int(builtin_alpha_ref_, wanted.alpha_ref);
    }
    builtin_synced_ = wanted;
    builtin_valid_ = true;
}

}  // namespace nfsu::render::gl
