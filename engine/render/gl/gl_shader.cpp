#include "render/gl/gl_resources.h"

#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/log.h"

namespace nfsu::render::gl {
namespace {

constexpr GLuint kInvalidIndex = 0xFFFFFFFFu;

const char* const kBuiltinUniforms = R"GLSL(
uniform vec4 render_viewport;
uniform vec2 render_inv_viewport;
uniform int render_alpha_enabled;
uniform int render_alpha_func;
uniform int render_alpha_ref;
)GLSL";

std::string vertex_prelude() {
    return std::string(kBuiltinUniforms) + R"GLSL(
// Legacy-style projection input: clip z in [0,w], y up, rasterized into row-0-top targets.
vec4 render_to_clip(vec4 c) {
    c.z = 2.0 * c.z - c.w;
    c.y = -c.y;
    c.xy += render_inv_viewport * c.w;
    return c;
}
// Top-left pixel coordinates (0..viewport) to the renderer's row-0-top clip space.
vec4 render_pixel_to_clip(vec2 pixel, float z) {
    vec2 ndc = (pixel + 0.5 - render_viewport.xy) / render_viewport.zw * 2.0 - 1.0;
    return vec4(ndc, 2.0 * z - 1.0, 1.0);
}
// Normalized BGRA vertex bytes (D3DCOLOR order) to RGBA.
vec4 render_bgra(vec4 c) {
    return c.bgra;
}
)GLSL";
}

std::string fragment_prelude() {
    return std::string(kBuiltinUniforms) + R"GLSL(
out vec4 render_frag_color;

bool render_alpha_pass(int a) {
    int r = render_alpha_ref;
    switch (render_alpha_func) {
        case 0: return false;
        case 1: return a < r;
        case 2: return a == r;
        case 3: return a <= r;
        case 4: return a > r;
        case 5: return a != r;
        case 6: return a >= r;
        default: return true;
    }
}

void render_out(vec4 c) {
    c = clamp(c, 0.0, 1.0);
    if (render_alpha_enabled != 0) {
        int a = int(c.a * 255.0 + 0.5);
        if (!render_alpha_pass(a)) discard;
    }
    render_frag_color = c;
}
)GLSL";
}

std::string build_source(ShaderStage stage, const char* source) {
    std::string out = "#version 330 core\n";
    out += stage == ShaderStage::Vertex ? vertex_prelude() : fragment_prelude();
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

void GlProgram::sync_builtin(const float viewport[4], const float inv_viewport[2], int alpha_enabled, int alpha_func,
                             int alpha_ref, uint64_t generation) {
    // The device bumps the generation only when viewport or alpha-test state changes, so an unchanged
    // frame state costs one integer compare per draw.
    if (builtin_sync_generation_ == generation) return;
    bool viewport_changed = !builtin_valid_;
    if (!viewport_changed)
        for (int i = 0; i < 4; ++i)
            if (viewport[i] != builtin_viewport_cache_[i]) viewport_changed = true;
    bool inv_changed = !builtin_valid_;
    if (!inv_changed)
        for (int i = 0; i < 2; ++i)
            if (inv_viewport[i] != builtin_inv_cache_[i]) inv_changed = true;
    const bool alpha_changed = !builtin_valid_ || alpha_enabled != builtin_alpha_enabled_cache_ ||
                               alpha_func != builtin_alpha_func_cache_ || alpha_ref != builtin_alpha_ref_cache_;
    if (!viewport_changed && !inv_changed && !alpha_changed) return;
    const GlApi& gl = state_->api();
    if (viewport_changed && builtin_viewport_ >= 0) {
        state_->note_call();
        gl.glUniform4fv(builtin_viewport_, 1, viewport);
    }
    if (inv_changed && builtin_inv_viewport_ >= 0) {
        state_->note_call();
        gl.glUniform2f(builtin_inv_viewport_, inv_viewport[0], inv_viewport[1]);
    }
    if (alpha_changed) {
        if (builtin_alpha_enabled_ >= 0) {
            state_->note_call();
            gl.glUniform1i(builtin_alpha_enabled_, alpha_enabled);
        }
        if (builtin_alpha_func_ >= 0) {
            state_->note_call();
            gl.glUniform1i(builtin_alpha_func_, alpha_func);
        }
        if (builtin_alpha_ref_ >= 0) {
            state_->note_call();
            gl.glUniform1i(builtin_alpha_ref_, alpha_ref);
        }
    }
    std::memcpy(builtin_viewport_cache_, viewport, 4 * sizeof(float));
    std::memcpy(builtin_inv_cache_, inv_viewport, 2 * sizeof(float));
    builtin_alpha_enabled_cache_ = alpha_enabled;
    builtin_alpha_func_cache_ = alpha_func;
    builtin_alpha_ref_cache_ = alpha_ref;
    builtin_valid_ = true;
    builtin_sync_generation_ = generation;
}

}  // namespace nfsu::render::gl
