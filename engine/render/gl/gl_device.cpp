#include "render/gl/gl_device.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "core/file.h"
#include "core/log.h"
#include "platform/gl_context.h"
#include "render/gl/gl_driver_log.h"
#include "render/gl/gl_resources.h"
#include "render/gl/gl_state.h"

namespace nfsu::render::gl {
namespace {

GLenum gl_primitive(PrimitiveTopology t) {
    switch (t) {
        case PrimitiveTopology::TriangleList:
            return GL_TRIANGLES;
        case PrimitiveTopology::TriangleStrip:
            return GL_TRIANGLE_STRIP;
        case PrimitiveTopology::TriangleFan:
            return GL_TRIANGLE_FAN;
        case PrimitiveTopology::LineList:
            return GL_LINES;
    }
    return GL_TRIANGLES;
}

GLenum gl_compare(CompareFunc f) {
    switch (f) {
        case CompareFunc::Never:
            return GL_NEVER;
        case CompareFunc::Less:
            return GL_LESS;
        case CompareFunc::Equal:
            return GL_EQUAL;
        case CompareFunc::LessEqual:
            return GL_LEQUAL;
        case CompareFunc::Greater:
            return GL_GREATER;
        case CompareFunc::NotEqual:
            return GL_NOTEQUAL;
        case CompareFunc::GreaterEqual:
            return GL_GEQUAL;
        case CompareFunc::Always:
            return GL_ALWAYS;
    }
    return GL_ALWAYS;
}

GLenum gl_blend(BlendFactor f) {
    switch (f) {
        case BlendFactor::Zero:
            return GL_ZERO;
        case BlendFactor::One:
            return GL_ONE;
        case BlendFactor::SrcAlpha:
            return GL_SRC_ALPHA;
        case BlendFactor::InvSrcAlpha:
            return GL_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::BlendFactor:
            return GL_CONSTANT_COLOR;
        case BlendFactor::InvBlendFactor:
            return GL_ONE_MINUS_CONSTANT_COLOR;
    }
    return GL_ONE;
}

GLenum gl_address(AddressMode m) {
    switch (m) {
        case AddressMode::Wrap:
            return GL_REPEAT;
        case AddressMode::Clamp:
            return GL_CLAMP_TO_EDGE;
    }
    return GL_REPEAT;
}

GLint gl_min_filter(const SamplerDesc& d) {
    const bool linear = d.min_filter == Filter::Linear;
    switch (d.mip_filter) {
        case MipFilter::None:
            return linear ? GL_LINEAR : GL_NEAREST;
        case MipFilter::Point:
            return linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
        case MipFilter::Linear:
            return linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
    }
    return GL_NEAREST;
}

struct SamplerHash {
    size_t operator()(const SamplerDesc& d) const {
        size_t h = 0;
        const auto mix = [&](uint8_t v) { h = h * 131u + v; };
        mix(static_cast<uint8_t>(d.address_u));
        mix(static_cast<uint8_t>(d.address_v));
        mix(static_cast<uint8_t>(d.address_w));
        mix(static_cast<uint8_t>(d.min_filter));
        mix(static_cast<uint8_t>(d.mag_filter));
        mix(static_cast<uint8_t>(d.mip_filter));
        return h;
    }
};

// Persistent VAO cache key: layout identity plus concrete vertex buffer bindings, effective offsets
// (including base vertex) and strides. Shared by all pipelines that use the same layout object.
struct VaoKey {
    const VertexLayout* layout = nullptr;
    uint64_t layout_hash = 0;
    GLuint buffers[8] = {};
    uint32_t offsets[8] = {};
    uint32_t strides[8] = {};

    bool operator==(const VaoKey& o) const {
        if (layout != o.layout || layout_hash != o.layout_hash) return false;
        for (int i = 0; i < 8; ++i) {
            if (buffers[i] != o.buffers[i] || offsets[i] != o.offsets[i] || strides[i] != o.strides[i]) return false;
        }
        return true;
    }
};

struct VaoKeyHash {
    size_t operator()(const VaoKey& k) const {
        uint64_t h = k.layout_hash ^ (uint64_t(reinterpret_cast<uintptr_t>(k.layout)) * 0x9e3779b97f4a7c15ull);
        const auto mix = [&](uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); };
        for (int i = 0; i < 8; ++i) {
            mix(k.buffers[i]);
            mix(k.offsets[i]);
            mix(k.strides[i]);
        }
        return size_t(h);
    }
};

bool debug_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("NFSU_GL_DEBUG");
        return v && *v && std::strcmp(v, "0") != 0;
    }();
    return on;
}

bool profile_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("NFSU_GL_PROFILE");
        return v && *v && std::strcmp(v, "0") != 0;
    }();
    return on;
}

// NFSU_GL_PROFILE=finish waits for the graphics card after every frame. A hidden window never presents, so without
// this its frame times leave out what the card still has to do.
bool profile_finish() {
    static const bool on = [] {
        const char* v = std::getenv("NFSU_GL_PROFILE");
        return v && std::strcmp(v, "finish") == 0;
    }();
    return on;
}

struct ContextDeleter {
    void operator()(void* context) const { platform::gl_destroy_context(context); }
};
using ContextPtr = std::unique_ptr<void, ContextDeleter>;

class GlDevice final : public Device, private GlResourceObserver {
public:
    GlDevice(ContextPtr context, std::shared_ptr<GlState> state, const DeviceDesc& desc)
        : context_(std::move(context)),
          state_(std::move(state)),
          debug_(debug_enabled()),
          profile_(profile_enabled()),
          width_(desc.width),
          height_(desc.height),
          serial_(next_device_serial()),
          look_(desc.look),
          reflections_(desc.reflections),
          vsync_(desc.vsync) {
        const GlApi& gl = state_->api();
        const char* version = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
        const char* renderer = reinterpret_cast<const char*>(gl.glGetString(GL_RENDERER));
        log_line("Grafik: %s (%s)", renderer ? renderer : "?", version ? version : "?");
        log_driver_once(gl);
        read_limits(gl);
        state_->note_call();
        state_->api().glGenVertexArrays(1, &dummy_vao_);
        state_->bind_vao(dummy_vao_);
        GLint ubo_align = 0;
        gl.glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &ubo_align);
        uniform_align_ = ubo_align > 0 ? uint32_t(ubo_align) : 1u;
        builtin_.alpha_func = static_cast<int>(CompareFunc::Always);
        vao_cache_.reserve(1024);
        create_back_buffer(width_, height_);
        bind_back_buffer();
        state_->set_scissor_enabled(false);
        state_->set_resource_observer(this);
        platform::gl_set_swap_interval(vsync_);
    }

    GlDevice(const GlDevice&) = delete;
    GlDevice& operator=(const GlDevice&) = delete;
    GlDevice(GlDevice&&) = delete;
    GlDevice& operator=(GlDevice&&) = delete;

    ~GlDevice() override {
        state_->set_resource_observer(nullptr);
        if (profile_ && frames_ > 0) {
            const double f = double(frames_);
            auto avg = [&](GlState::Counter c) { return double(prof_counters_[size_t(c)]) / f; };
            log_line(
                "Grafikprofil: %.0f Frames, %.1f Draws/Frame, %.1f GL-Aufrufe/Frame, %.1f GL-Zustandswechsel/Frame", f,
                avg(GlState::Counter::Draws), avg(GlState::Counter::Calls), avg(GlState::Counter::StateChanges));
            log_line("Grafikprofil Draws: %.1f indexiert, %.1f sofort, %.1f gesamt",
                     avg(GlState::Counter::IndexedDraws), avg(GlState::Counter::ImmediateDraws),
                     avg(GlState::Counter::Draws));
            log_line(
                "Grafikprofil Zustand: %.1f FBO, %.1f Pipeline, %.1f Pipeline-Bind, %.1f VAO-Bind, "
                "%.1f Programm, %.1f Textur, %.1f Sampler, %.1f Puffer",
                avg(GlState::Counter::Framebuffer), avg(GlState::Counter::Pipeline),
                avg(GlState::Counter::PipelineBinds), avg(GlState::Counter::VaoBinds), avg(GlState::Counter::Program),
                avg(GlState::Counter::Texture), avg(GlState::Counter::Sampler), avg(GlState::Counter::Buffer));
            log_line("Grafikprofil Vertex: %.1f Layouts/Frame, %.1f Attributaufrufe/Frame",
                     avg(GlState::Counter::VertexLayouts), avg(GlState::Counter::VertexAttribs));
            log_line("Grafikprofil Uniform: %.1f Uploads/Frame, %.1f Bytes/Frame", avg(GlState::Counter::UboUpdates),
                     avg(GlState::Counter::UboBytes));
        }
        for (auto& s : samplers_) state_->api().glDeleteSamplers(1, &s.second);
        samplers_.clear();
        clear_vao_cache();
        destroy_uniform_pool();
        stream_vbo_pool_ = {};
        stream_ibo16_pool_ = {};
        stream_ibo32_pool_ = {};
        back_target_.reset();
        back_depth_.reset();
        back_color_.reset();
        if (dummy_vao_) state_->api().glDeleteVertexArrays(1, &dummy_vao_);
    }

    bool begin_frame(uint32_t clear_argb) override {
        set_render_target(back_target_.get());
        set_viewport({0, 0, width_, height_});
        set_scissor_enabled(false);
        clear(ClearPlanes::ColorDepth, clear_argb, 1.0, 0);
        return true;
    }

    void end_frame(bool present) override {
        if (profile_) {
            ++frames_;
            for (size_t i = 0; i < size_t(GlState::Counter::Count); ++i)
                prof_counters_[i] += state_->count(GlState::Counter(i));
            state_->reset_counters();
        }
        if (profile_finish()) state_->api().glFinish();
        rotate_uniform_ring();
        if (!present) return;
        if (platform::gl_current_window_hidden()) return;
        const platform::GlContextInfo info = platform::current_gl_context();
        int dw = info.drawable_width;
        int dh = info.drawable_height;
        if (dw <= 0 || dh <= 0) {
            dw = width_;
            dh = height_;
        }
        state_->bind_read_fbo(back_target_->fbo());
        state_->bind_draw_fbo(0);
        state_->set_scissor_enabled(false);
        state_->set_color_mask(ColorMask{});
        const bool same = dw == width_ && dh == height_;
        state_->note_call();
        state_->api().glBlitFramebuffer(0, 0, width_, height_, 0, dh, dw, 0, GL_COLOR_BUFFER_BIT,
                                        same ? GL_NEAREST : GL_LINEAR);
        state_->check("Present");
        pipeline_ = nullptr;
        platform::gl_present();
    }

    void set_vsync(bool enabled) override {
        if (vsync_ == enabled) return;
        vsync_ = enabled;
        platform::gl_set_swap_interval(enabled);
    }

    void resize(int width, int height) override {
        if (width <= 0 || height <= 0) return;
        if (width == width_ && height == height_) return;
        const bool was_back = current_target_ == back_target_.get();
        width_ = width;
        height_ = height;
        create_back_buffer(width_, height_);
        if (was_back || current_target_ == nullptr) bind_back_buffer();
    }

    int width() const override { return width_; }
    int height() const override { return height_; }
    uint64_t serial() const override { return serial_; }
    Backend backend() const override { return Backend::OpenGl; }
    Look look() const override { return look_; }
    Reflections reflections() const override { return reflections_; }
    uint32_t max_samples(Format) const override { return max_samples_; }

    bool read_back_buffer(std::vector<uint8_t>& bgra) override {
        const size_t row_bytes = size_t(width_) * 4;
        std::vector<uint8_t> rgba(row_bytes * size_t(height_));
        const GLuint prev_read = state_->read_fbo();
        state_->bind_read_fbo(back_target_->fbo());
        state_->note_call(2);
        state_->api().glPixelStorei(GL_PACK_ALIGNMENT, 1);
        state_->api().glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        state_->api().glPixelStorei(GL_PACK_ALIGNMENT, 4);
        state_->bind_read_fbo(prev_read);
        state_->check("ReadBackBuffer");
        bgra.resize(rgba.size());
        for (size_t i = 0; i < size_t(width_) * height_; ++i) {
            bgra[i * 4 + 0] = rgba[i * 4 + 2];
            bgra[i * 4 + 1] = rgba[i * 4 + 1];
            bgra[i * 4 + 2] = rgba[i * 4 + 0];
            bgra[i * 4 + 3] = rgba[i * 4 + 3];
        }
        return true;
    }

    bool save_screenshot(const std::string& path) override {
        std::vector<uint8_t> bgra;
        if (!read_back_buffer(bgra)) return false;
        return write_bmp(path, uint32_t(width_), uint32_t(height_), bgra);
    }

    RenderTarget* back_buffer_target() const override { return back_target_.get(); }
    RenderTarget* current_target() const override { return current_target_; }

    void set_render_target(RenderTarget* target) override {
        if (!target) target = back_target_.get();
        auto* rt = dynamic_cast<GlRenderTarget*>(target);
        if (!rt) throw std::runtime_error("Fremdes Renderziel");
        current_target_ = rt;
        state_->bind_both_fbo(rt->fbo());
        // Direct3D 9 moves the viewport and scissor rectangle to the whole new target.
        set_viewport({0, 0, rt->width(), rt->height()});
        scissor_x_ = 0;
        scissor_y_ = 0;
        scissor_w_ = rt->width();
        scissor_h_ = rt->height();
        state_->set_scissor(0, 0, rt->width(), rt->height());
        apply_alpha_test();
    }

    void set_viewport(const Viewport& vp) override {
        if (vp.width <= 0 || vp.height <= 0) return;
        if (viewport_.x == vp.x && viewport_.y == vp.y && viewport_.width == vp.width && viewport_.height == vp.height)
            return;
        viewport_ = vp;
        state_->set_viewport(vp.x, vp.y, vp.width, vp.height);
        builtin_.viewport[0] = float(vp.x);
        builtin_.viewport[1] = float(vp.y);
        builtin_.viewport[2] = float(vp.width);
        builtin_.viewport[3] = float(vp.height);
        builtin_.inv_viewport[0] = 1.0f / float(vp.width);
        builtin_.inv_viewport[1] = 1.0f / float(vp.height);
        ++builtin_.generation;
    }

    Viewport viewport() const override { return viewport_; }

    void set_scissor(int x, int y, int width, int height) override {
        scissor_x_ = x;
        scissor_y_ = y;
        scissor_w_ = width;
        scissor_h_ = height;
        state_->set_scissor(x, y, width, height);
    }

    void set_scissor_enabled(bool enabled) override {
        scissor_enabled_ = enabled;
        state_->set_scissor_enabled(enabled);
    }

    void clear(ClearPlanes planes, uint32_t argb, double depth_value, int stencil_value) override {
        const bool depth = planes != ClearPlanes::Color;
        const bool stencil = planes == ClearPlanes::All;
        const PipelineDesc* active = pipeline_ ? &pipeline_->desc() : nullptr;
        state_->set_color_mask(ColorMask{});
        state_->set_depth_mask(true);
        state_->set_clear_color(argb_red(argb), argb_green(argb), argb_blue(argb), argb_alpha(argb));
        if (depth) state_->set_clear_depth(depth_value);
        if (stencil) state_->set_clear_stencil(stencil_value);
        GLbitfield mask = GL_COLOR_BUFFER_BIT;
        if (depth) mask |= GL_DEPTH_BUFFER_BIT;
        if (stencil) mask |= GL_STENCIL_BUFFER_BIT;
        state_->note_call();
        state_->api().glClear(mask);
        if (active) {
            state_->set_color_mask(active->color_mask);
            state_->set_depth_mask(active->depth.write);
        }
        state_->check("Clear");
    }

    void set_blend_color(float r, float g, float b, float a) override {
        blend_color_[0] = r;
        blend_color_[1] = g;
        blend_color_[2] = b;
        blend_color_[3] = a;
        state_->set_blend_color(r, g, b, a);
    }

    std::unique_ptr<Texture> create_texture(const TextureDesc& desc) override {
        return std::make_unique<GlTexture>(desc, state_);
    }

    std::unique_ptr<CubeTexture> create_cube_texture(const CubeTextureDesc& desc) override {
        return std::make_unique<GlCubeTexture>(desc, state_);
    }

    std::unique_ptr<Buffer> create_buffer(const BufferDesc& desc) override {
        return std::make_unique<GlBuffer>(desc, state_);
    }

    void copy_scaled(RenderTarget* from, const Viewport& part, RenderTarget* to) override {
        const GLuint prev_draw = state_->draw_fbo();
        const GLuint prev_read = state_->read_fbo();
        state_->bind_read_fbo(static_cast<GlRenderTarget*>(from)->fbo());
        state_->bind_draw_fbo(static_cast<GlRenderTarget*>(to)->fbo());
        state_->set_scissor_enabled(false);
        state_->set_color_mask(ColorMask{});
        state_->note_call();
        state_->api().glBlitFramebuffer(part.x, part.y, part.x + part.width, part.y + part.height, 0, 0, to->width(),
                                        to->height(), GL_COLOR_BUFFER_BIT, GL_LINEAR);
        state_->bind_read_fbo(prev_read);
        state_->bind_draw_fbo(prev_draw);
        state_->set_scissor_enabled(scissor_enabled_);
        if (pipeline_) state_->set_color_mask(pipeline_->desc().color_mask);
        state_->check("CopyScaled");
    }

    std::unique_ptr<Shader> create_shader(ShaderStage stage, const ShaderCode& code) override {
        return std::make_unique<GlShader>(stage, code, state_);
    }

    std::unique_ptr<Program> create_program(const ProgramDesc& desc) override {
        return std::make_unique<GlProgram>(desc, state_);
    }

    std::unique_ptr<Pipeline> create_pipeline(const PipelineDesc& desc) override {
        auto* program = dynamic_cast<GlProgram*>(desc.program);
        if (!program || !desc.layout) throw std::runtime_error("Pipeline ohne Programm oder Vertexlayout");
        return std::make_unique<GlPipeline>(desc, program, state_);
    }

    std::unique_ptr<RenderTarget> create_render_target(Texture* color, uint32_t level, Texture* depth) override {
        auto* c = dynamic_cast<GlTexture*>(color);
        auto* d = depth ? dynamic_cast<GlTexture*>(depth) : nullptr;
        if (!c || (depth && !d)) throw std::runtime_error("Renderziel mit fremder Textur");
        return std::make_unique<GlRenderTarget>(c, level, d, state_);
    }

    std::unique_ptr<RenderTarget> create_cube_render_target(CubeTexture* cube, CubeFace face, uint32_t level,
                                                            Texture* depth) override {
        auto* c = dynamic_cast<GlCubeTexture*>(cube);
        auto* d = depth ? dynamic_cast<GlTexture*>(depth) : nullptr;
        if (!c || (depth && !d)) throw std::runtime_error("Wuerfel-Renderziel mit fremder Textur");
        return std::make_unique<GlRenderTarget>(CubeLevel{c, face, level}, d, state_);
    }

    std::unique_ptr<Query> create_query() override { return std::make_unique<GlQuery>(state_); }

    void bind_pipeline(Pipeline* pipeline) override {
        if (!pipeline) {
            pipeline_ = nullptr;
            state_->bind_vao(dummy_vao_);
            state_->use_program(0);
            return;
        }
        auto* p = dynamic_cast<GlPipeline*>(pipeline);
        if (!p) throw std::runtime_error("Fremde Pipeline");
        if (pipeline_ == p) return;
        pipeline_ = p;
        state_->add(GlState::Counter::PipelineBinds);
        const PipelineDesc& d = p->desc();
        state_->use_program(p->program()->id());
        state_->set_depth_test(d.depth.test);
        state_->set_depth_func(gl_compare(d.depth.func));
        state_->set_depth_mask(d.depth.write);
        state_->set_blend(d.blend.enabled, gl_blend(d.blend.src), gl_blend(d.blend.dst));
        state_->set_cull(d.cull);
        state_->set_color_mask(d.color_mask);
        apply_alpha_test();
    }

    // With several samples per pixel the alpha test cuts out part of a pixel (shaders/gl/prelude.ps.glsl).
    void apply_alpha_test() {
        if (!pipeline_) return;
        const PipelineDesc& d = pipeline_->desc();
        auto* color = current_target_ ? dynamic_cast<GlTexture*>(current_target_->color_texture()) : nullptr;
        const bool partial = d.alpha_test && !d.blend.enabled && color && color->target() == GL_TEXTURE_2D_MULTISAMPLE;
        if (partial != partial_alpha_) {
            const GlApi& gl = state_->api();
            partial ? gl.glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE) : gl.glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
            partial_alpha_ = partial;
        }
        const int alpha_enabled = partial ? 2 : d.alpha_test ? 1 : 0;
        const int alpha_func = static_cast<int>(d.alpha_func);
        const int alpha_ref = static_cast<int>(std::lround(std::clamp(d.alpha_ref, 0.0f, 1.0f) * 255.0f));
        if (builtin_.alpha_enabled != alpha_enabled || builtin_.alpha_func != alpha_func ||
            builtin_.alpha_ref != alpha_ref) {
            builtin_.alpha_enabled = alpha_enabled;
            builtin_.alpha_func = alpha_func;
            builtin_.alpha_ref = alpha_ref;
            ++builtin_.generation;
        }
    }

    void set_vertex_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t stride) override {
        if (slot >= 8) return;
        const uint64_t epoch = state_->buffer_epoch();
        VertexSlot& v = vertex_[slot];
        if (v.buffer == buffer && v.offset == offset && v.stride == stride && v.epoch == epoch) return;
        GlBuffer* gl = to_gl_buffer(buffer);
        v = {buffer, gl, gl ? gl->id() : 0, offset, stride, epoch};
        ++vertex_binding_epoch_;
    }

    void set_index_buffer(Buffer* buffer) override {
        const uint64_t epoch = state_->buffer_epoch();
        if (index_buffer_ == buffer && index_epoch_ == epoch) return;
        index_buffer_ = buffer;
        GlBuffer* gl = to_gl_buffer(buffer);
        index_gl_ = gl;
        index_id_ = gl ? gl->id() : 0;
        index_epoch_ = epoch;
        ++vertex_binding_epoch_;
    }

    void set_texture(uint32_t slot, Texture* texture, const SamplerDesc& sampler) override {
        if (slot >= 16) return;
        const GLuint sampler_id = slot_sampler(slot, sampler);
        const uint64_t epoch = state_->texture_epoch();
        if (textures_[slot] != texture || cube_textures_[slot] != nullptr || texture_epochs_[slot] != epoch) {
            textures_[slot] = texture;
            cube_textures_[slot] = nullptr;
            GlTexture* tex = to_gl_texture(texture);
            texture_ids_[slot] = tex ? tex->id() : 0;
            cube_ids_[slot] = 0;
            texture_epochs_[slot] = epoch;
        }
        state_->bind_texture_unit(int(slot), GL_TEXTURE_2D, texture_ids_[slot]);
        state_->bind_sampler(int(slot), sampler_id);
    }

    void set_cube_texture(uint32_t slot, CubeTexture* texture, const SamplerDesc& sampler) override {
        if (slot >= 16) return;
        const GLuint sampler_id = slot_sampler(slot, sampler);
        const uint64_t epoch = state_->texture_epoch();
        if (cube_textures_[slot] != texture || textures_[slot] != nullptr || texture_epochs_[slot] != epoch) {
            textures_[slot] = nullptr;
            cube_textures_[slot] = texture;
            GlCubeTexture* tex = to_gl_cube_texture(texture);
            texture_ids_[slot] = 0;
            cube_ids_[slot] = tex ? tex->id() : 0;
            texture_epochs_[slot] = epoch;
        }
        state_->bind_texture_unit(int(slot), GL_TEXTURE_CUBE_MAP, cube_ids_[slot]);
        state_->bind_sampler(int(slot), sampler_id);
    }

    void set_constant_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t size) override {
        if (slot >= 16) return;
        const uint64_t epoch = state_->buffer_epoch();
        GlBuffer* gl = to_gl_buffer(buffer);
        const bool streamed = gl && gl->kind() == BufferKind::Uniform;
        const uint32_t version = streamed ? gl->uniform_version() : 0;
        UniformSlot& u = uniforms_[slot];
        if (u.buffer == buffer && u.offset == offset && u.size == size && u.epoch == epoch && u.version == version &&
            u.frame == uniform_generation_)
            return;
        u.buffer = buffer;
        u.offset = offset;
        u.size = size;
        if (streamed) {
            u.gl = gl;
            uniform_active_mask_ |= (1u << slot);
            upload_uniform_slot(slot, epoch);
            return;
        }
        u.gl = nullptr;
        u.id = gl ? gl->id() : 0;
        u.version = 0;
        u.epoch = epoch;
        u.frame = uniform_generation_;
        uniform_active_mask_ &= ~(1u << slot);
        state_->bind_uniform_buffer(int(slot), u.id, offset, size);
    }

    void bind_uniform_range(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t size) override {
        if (slot >= 16) return;
        GlBuffer* gl = to_gl_buffer(buffer);
        if (!gl || gl->kind() != BufferKind::Uniform) return;
        UniformSlot& u = uniforms_[slot];
        const uint64_t epoch = state_->buffer_epoch();
        if (const UniformPoolEntry* e = cached_upload(*gl)) {
            u = {buffer, gl, e->id, offset, size, gl->uniform_version(), epoch, uniform_generation_};
            uniform_active_mask_ |= (1u << slot);
            state_->bind_uniform_buffer(int(slot), e->id, offset, size);
            return;
        }
        // The buffer was updated without being uploaded in this frame; upload it whole, then bind the slice.
        u.buffer = buffer;
        u.gl = gl;
        u.offset = 0;
        u.size = 0;
        upload_uniform_slot(slot, epoch);
        if (const UniformPoolEntry* e = cached_upload(*gl)) {
            u.offset = offset;
            u.size = size;
            u.id = e->id;
            state_->bind_uniform_buffer(int(slot), e->id, offset, size);
        }
    }

    uint32_t uniform_buffer_alignment() const override { return uniform_align_; }

    void draw(PrimitiveTopology topology, uint32_t first_vertex, uint32_t vertex_count,
              uint32_t instance_count) override {
        if (instance_count == 0 || vertex_count == 0) return;
        if (!flush_draw_state()) return;
        state_->note_call();
        if (instance_count > 1)
            state_->api().glDrawArraysInstanced(gl_primitive(topology), GLint(first_vertex), GLsizei(vertex_count),
                                                GLsizei(instance_count));
        else
            state_->api().glDrawArrays(gl_primitive(topology), GLint(first_vertex), GLsizei(vertex_count));
        state_->add(GlState::Counter::Draws);
        state_->check("Draw");
    }

    // NOLINTNEXTLINE(readability-function-size): render::Device gives the parameters
    void draw_indexed(PrimitiveTopology topology, uint32_t index_count, uint32_t first_index, int32_t base_vertex,
                      uint32_t instance_count, uint32_t) override {
        if (instance_count == 0 || index_count == 0) return;
        if (!flush_draw_state()) return;
        GlBuffer* ib = index_gl_;
        if (!ib) return;
        const bool index32 = ib->index32();
        const GLenum type = index32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
        const uintptr_t byte_offset = uintptr_t(first_index) * (index32 ? 4u : 2u);
        const void* ptr = reinterpret_cast<const void*>(byte_offset);
        state_->note_call();
        if (instance_count > 1)
            state_->api().glDrawElementsInstancedBaseVertex(gl_primitive(topology), GLsizei(index_count), type, ptr,
                                                            GLsizei(instance_count), base_vertex);
        else
            state_->api().glDrawElementsBaseVertex(gl_primitive(topology), GLsizei(index_count), type, ptr,
                                                   base_vertex);
        state_->add(GlState::Counter::Draws);
        state_->add(GlState::Counter::IndexedDraws);
        state_->check("DrawIndexed");
    }

    void draw_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                        uint32_t stride) override {
        if (!pipeline_ || vertex_count == 0 || stride == 0) return;
        const VertexSlot previous = vertex_[0];
        stage_immediate_vertices(vertices, vertex_count * stride, stride);
        state_->add(GlState::Counter::ImmediateDraws);
        draw(topology, 0, vertex_count, 1);
        vertex_[0] = previous;
        ++vertex_binding_epoch_;
    }

    // NOLINTNEXTLINE(readability-function-size): render::Device gives the parameters
    void draw_indexed_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                                uint32_t stride, const void* indices, uint32_t index_count, bool index32) override {
        if (!pipeline_ || vertex_count == 0 || index_count == 0 || stride == 0) return;
        const VertexSlot previous = vertex_[0];
        Buffer* previous_indices = index_buffer_;
        stage_immediate_vertices(vertices, vertex_count * stride, stride);
        const uint32_t index_bytes = index_count * (index32 ? 4u : 2u);
        set_index_buffer(acquire_stream(index32 ? stream_ibo32_pool_ : stream_ibo16_pool_,
                                        {index_bytes, BufferKind::Index, BufferUsage::Dynamic, index32}, indices));
        state_->add(GlState::Counter::ImmediateDraws);
        draw_indexed(topology, index_count, 0, 0, 1, vertex_count);
        vertex_[0] = previous;
        ++vertex_binding_epoch_;
        set_index_buffer(previous_indices);
    }

    StateSnapshot save_state() const override {
        StateSnapshot s;
        s.target = current_target_;
        s.viewport = viewport_;
        s.scissor_x = scissor_x_;
        s.scissor_y = scissor_y_;
        s.scissor_w = scissor_w_;
        s.scissor_h = scissor_h_;
        s.scissor_enabled = scissor_enabled_;
        s.pipeline = pipeline_;
        for (int i = 0; i < 8; ++i) {
            s.vertex_buffers[i] = vertex_[i].buffer;
            s.vertex_offsets[i] = vertex_[i].offset;
            s.vertex_strides[i] = vertex_[i].stride;
        }
        s.index_buffer = index_buffer_;
        for (int i = 0; i < 16; ++i) {
            s.textures[i] = textures_[i];
            s.cube_textures[i] = cube_textures_[i];
            s.sampler_descs[i] = sampler_descs_[i];
            s.uniform_buffers[i] = uniforms_[i].buffer;
            s.uniform_offsets[i] = uniforms_[i].offset;
            s.uniform_sizes[i] = uniforms_[i].size;
        }
        for (int i = 0; i < 4; ++i) s.blend_color[i] = blend_color_[i];
        return s;
    }

    void restore_state(const StateSnapshot& s) override {
        const auto alive = [&](const void* resource) { return state_->resource_alive(resource); };
        set_render_target(alive(s.target) ? s.target : back_target_.get());
        set_viewport(s.viewport);
        set_scissor(s.scissor_x, s.scissor_y, s.scissor_w, s.scissor_h);
        set_scissor_enabled(s.scissor_enabled);
        set_blend_color(s.blend_color[0], s.blend_color[1], s.blend_color[2], s.blend_color[3]);
        for (int i = 0; i < 8; ++i) {
            Buffer* vb = alive(s.vertex_buffers[i]) ? s.vertex_buffers[i] : nullptr;
            set_vertex_buffer(uint32_t(i), vb, s.vertex_offsets[i], s.vertex_strides[i]);
        }
        set_index_buffer(alive(s.index_buffer) ? s.index_buffer : nullptr);
        bind_pipeline(alive(s.pipeline) ? s.pipeline : nullptr);
        for (int i = 0; i < 16; ++i) {
            CubeTexture* cube = alive(s.cube_textures[i]) ? s.cube_textures[i] : nullptr;
            Texture* texture = (!cube && alive(s.textures[i])) ? s.textures[i] : nullptr;
            if (cube)
                set_cube_texture(uint32_t(i), cube, s.sampler_descs[i]);
            else
                set_texture(uint32_t(i), texture, s.sampler_descs[i]);
            Buffer* uniform = alive(s.uniform_buffers[i]) ? s.uniform_buffers[i] : nullptr;
            set_constant_buffer(uint32_t(i), uniform, s.uniform_offsets[i], s.uniform_sizes[i]);
        }
    }

private:
    // What a vertex buffer slot is bound to. epoch: GlState::buffer_epoch() of the lookup, an older one is stale.
    struct VertexSlot {
        Buffer* buffer = nullptr;
        GlBuffer* gl = nullptr;
        GLuint id = 0;
        uint32_t offset = 0;
        uint32_t stride = 0;
        uint64_t epoch = 0;
    };
    // The same for a uniform block. gl is only set for buffers of kind Uniform, which are uploaded when they are used;
    // version and frame (uniform_generation_) say which content the slot has.
    struct UniformSlot {
        Buffer* buffer = nullptr;
        GlBuffer* gl = nullptr;
        GLuint id = 0;
        uint32_t offset = 0;
        uint32_t size = 0;
        uint32_t version = 0;
        uint64_t epoch = 0;
        uint64_t frame = 0;
    };

    struct VaoEntry {
        GLuint vao = 0;
        GLuint index_buffer = 0;
    };

    void resource_destroyed(const void* resource) override {
        // A resource can disappear while its pointer is still cached as the current binding (for
        // example when a mode releases its textures or a per-frame shader pool is reset). Clear
        // every reference so later draws and state snapshots never touch freed memory.
        if (pipeline_ == resource) pipeline_ = nullptr;
        if (current_target_ == resource) {
            current_target_ = back_target_.get();
            if (back_target_) state_->bind_both_fbo(back_target_->fbo());
        }
        forget_geometry(resource);
        forget_textures(resource);
        forget_uniforms(resource);
        // Uniform buffers have no GL name, so their destruction cannot be detected by an epoch
        // check in the typed lookup cache. Drop the cache on every resource destruction; this is
        // cold compared with drawing. A destroyed pipeline may also release its VertexLayout,
        // whose address the VAO fast path compares without hashing.
        last_vao_valid_ = false;
        last_buffer_ = nullptr;
        last_gl_buffer_ = nullptr;
        buffer_types_.clear();
    }

    void forget_geometry(const void* resource) {
        for (VertexSlot& v : vertex_) {
            if (v.buffer != resource) continue;
            v.buffer = nullptr;
            v.gl = nullptr;
            v.id = 0;
            v.epoch = state_->buffer_epoch();
            ++vertex_binding_epoch_;
        }
        if (index_buffer_ != resource) return;
        index_buffer_ = nullptr;
        index_gl_ = nullptr;
        index_id_ = 0;
        index_epoch_ = state_->buffer_epoch();
        ++vertex_binding_epoch_;
    }

    void forget_textures(const void* resource) {
        for (int i = 0; i < 16; ++i) {
            if (textures_[i] == resource) {
                textures_[i] = nullptr;
                texture_ids_[i] = 0;
                texture_epochs_[i] = state_->texture_epoch();
            }
            if (cube_textures_[i] == resource) {
                cube_textures_[i] = nullptr;
                cube_ids_[i] = 0;
                texture_epochs_[i] = state_->texture_epoch();
            }
        }
        if (last_texture_ == resource) {
            last_texture_ = nullptr;
            last_gl_texture_ = nullptr;
        }
        if (last_cube_ == resource) {
            last_cube_ = nullptr;
            last_gl_cube_ = nullptr;
        }
    }

    void forget_uniforms(const void* resource) {
        for (uint32_t i = 0; i < 16; ++i) {
            UniformSlot& u = uniforms_[i];
            if (u.buffer != resource) continue;
            u.buffer = nullptr;
            u.gl = nullptr;
            u.id = 0;
            u.version = 0;
            u.epoch = state_->buffer_epoch();
            u.frame = 0;
            uniform_active_mask_ &= ~(1u << i);
        }
    }

    // Draws to the back buffer again, viewport and scissor over its whole size.
    void bind_back_buffer() {
        current_target_ = back_target_.get();
        state_->bind_both_fbo(back_target_->fbo());
        set_viewport({0, 0, width_, height_});
        scissor_x_ = 0;
        scissor_y_ = 0;
        scissor_w_ = width_;
        scissor_h_ = height_;
        state_->set_scissor(0, 0, width_, height_);
    }

    GLuint slot_sampler(uint32_t slot, const SamplerDesc& sampler) {
        if (!(sampler_descs_[slot] == sampler) || sampler_ids_[slot] == 0) {
            sampler_descs_[slot] = sampler;
            sampler_ids_[slot] = get_sampler(sampler);
        }
        return sampler_ids_[slot];
    }

    void create_back_buffer(int w, int h) {
        if (w <= 0) w = 1;
        if (h <= 0) h = 1;
        back_target_.reset();
        back_depth_.reset();
        back_color_.reset();
        TextureDesc cd;
        cd.width = uint32_t(w);
        cd.height = uint32_t(h);
        cd.mip_levels = 1;
        cd.format = Format::BGRA8;
        cd.render_target = true;
        back_color_ = std::make_unique<GlTexture>(cd, state_);
        TextureDesc dd;
        dd.width = uint32_t(w);
        dd.height = uint32_t(h);
        dd.mip_levels = 1;
        dd.format = Format::Depth24Stencil8;
        dd.render_target = true;
        back_depth_ = std::make_unique<GlTexture>(dd, state_);
        back_target_ = std::make_unique<GlRenderTarget>(back_color_.get(), 0, back_depth_.get(), state_);
    }

    void read_limits(const GlApi& gl) {
        GLint samples = 1;
        gl.glGetIntegerv(GL_MAX_SAMPLES, &samples);
        max_samples_ = samples >= 8 ? 8 : samples >= 4 ? 4 : 1;
        // Not in the core before 4.6, but every driver has it. Without it the call fails and leaves the 1.
        gl.glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &max_anisotropy_);
        gl.glGetError();
    }

    GLuint get_sampler(const SamplerDesc& d) {
        auto it = samplers_.find(d);
        if (it != samplers_.end()) return it->second;
        GLuint id = 0;
        const GlApi& gl = state_->api();
        gl.glGenSamplers(1, &id);
        gl.glSamplerParameteri(id, GL_TEXTURE_WRAP_S, GLint(gl_address(d.address_u)));
        gl.glSamplerParameteri(id, GL_TEXTURE_WRAP_T, GLint(gl_address(d.address_v)));
        gl.glSamplerParameteri(id, GL_TEXTURE_WRAP_R, GLint(gl_address(d.address_w)));
        gl.glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, d.mag_filter == Filter::Linear ? GL_LINEAR : GL_NEAREST);
        gl.glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, gl_min_filter(d));
        // The enhanced look reads mipmapped textures with the anisotropic filter.
        if (look_ == Look::Enhanced && max_anisotropy_ > 1 && d.min_filter == Filter::Linear &&
            d.mip_filter != MipFilter::None)
            gl.glSamplerParameteri(id, GL_TEXTURE_MAX_ANISOTROPY, max_anisotropy_);
        samplers_.emplace(d, id);
        return id;
    }

    // Each upload gets its own buffer object, written once and reused only after several frames. Writing
    // into a shared arena while earlier draws reference it makes Apple's Metal-backed GL flush and submit
    // the command buffer on every glBufferSubData, which made frames many times slower.
    static constexpr uint64_t kUniformFrames = 4;

    struct UniformPoolEntry {
        GLuint id = 0;
        uint64_t last_frame = 0;
        uint64_t token = 0;
        bool free = true;
    };
    struct UniformAllocation {
        GLuint id = 0;
        uint32_t pool_index = 0;
        uint64_t token = 0;
    };

    void destroy_uniform_pool() {
        const GlApi& gl = state_->api();
        for (UniformPoolEntry& e : uniform_pool_) {
            if (!e.id) continue;
            state_->forget_buffer(e.id);
            state_->note_call();
            gl.glDeleteBuffers(1, &e.id);
            e.id = 0;
        }
        uniform_pool_.clear();
        uniform_free_.clear();
    }

    UniformAllocation uniform_upload(uint32_t slot, const void* data, uint32_t bytes) {
        uint32_t index = 0;
        if (!uniform_free_.empty()) {
            index = uniform_free_.back();
            uniform_free_.pop_back();
        } else {
            GLuint id = 0;
            state_->note_call();
            state_->api().glGenBuffers(1, &id);
            index = uint32_t(uniform_pool_.size());
            uniform_pool_.push_back(UniformPoolEntry{id, 0, 0, true});
        }
        UniformPoolEntry& entry = uniform_pool_[index];
        entry.free = false;
        entry.last_frame = uniform_generation_;
        entry.token = ++uniform_token_;
        // Bind the range first (it also sets the generic GL_UNIFORM_BUFFER binding) and upload on it,
        // saving one bind call per upload.
        state_->bind_uniform_buffer(static_cast<int>(slot), entry.id, 0, 0);
        state_->add(GlState::Counter::UboUpdates);
        state_->add(GlState::Counter::UboBytes, bytes);
        state_->note_call();
        state_->api().glBufferData(GL_UNIFORM_BUFFER, GLsizeiptr(bytes), data, GL_DYNAMIC_DRAW);
        return {entry.id, index, entry.token};
    }

    void rotate_uniform_ring() {
        ++uniform_generation_;
        for (uint32_t i = 0; i < uint32_t(uniform_pool_.size()); ++i) {
            UniformPoolEntry& e = uniform_pool_[i];
            if (!e.free && e.last_frame + kUniformFrames <= uniform_generation_) {
                e.free = true;
                uniform_free_.push_back(i);
            }
        }
        retire_stream_pool(stream_vbo_pool_);
        retire_stream_pool(stream_ibo16_pool_);
        retire_stream_pool(stream_ibo32_pool_);
    }

    struct StreamPoolEntry {
        std::unique_ptr<GlBuffer> buffer;
        uint64_t last_frame = 0;
        bool free = true;
    };
    struct StreamPool {
        std::vector<StreamPoolEntry> entries;
        std::vector<uint32_t> free_list;
    };

    GlBuffer* acquire_stream(StreamPool& pool, const BufferDesc& desc, const void* data) {
        const uint32_t bytes = desc.size;
        uint32_t index = 0;
        if (!pool.free_list.empty()) {
            index = pool.free_list.back();
            pool.free_list.pop_back();
        } else {
            StreamPoolEntry entry;
            BufferDesc pooled = desc;
            pooled.size = (std::max)(bytes, 256u);
            entry.buffer = std::make_unique<GlBuffer>(pooled, state_);
            index = uint32_t(pool.entries.size());
            pool.entries.push_back(std::move(entry));
        }
        StreamPoolEntry& entry = pool.entries[index];
        entry.free = false;
        entry.last_frame = uniform_generation_;
        const GLuint prev = state_->array_buffer();
        state_->bind_buffer(GL_ARRAY_BUFFER, entry.buffer->id());
        state_->note_call();
        state_->api().glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(bytes), data, GL_STREAM_DRAW);
        state_->bind_buffer(GL_ARRAY_BUFFER, prev);
        return entry.buffer.get();
    }

    void retire_stream_pool(StreamPool& pool) const {
        for (uint32_t i = 0; i < uint32_t(pool.entries.size()); ++i) {
            StreamPoolEntry& e = pool.entries[i];
            if (!e.free && e.last_frame + kUniformFrames <= uniform_generation_) {
                e.free = true;
                pool.free_list.push_back(i);
            }
        }
    }

    // Puts vertices that live only for one draw into slot 0. The caller puts the previous slot back.
    void stage_immediate_vertices(const void* vertices, uint32_t bytes, uint32_t stride) {
        GlBuffer* gl = acquire_stream(stream_vbo_pool_, {bytes, BufferKind::Vertex, BufferUsage::Dynamic}, vertices);
        vertex_[0] = {gl, gl, gl->id(), 0, stride, state_->buffer_epoch()};
        ++vertex_binding_epoch_;
    }

    // The upload of the buffer's current content, while it has not been recycled.
    const UniformPoolEntry* cached_upload(GlBuffer& buffer) const {
        const UniformUploadCache& cache = buffer.uniform_upload_cache();
        if (cache.pool_index >= uniform_pool_.size() || cache.token == 0) return nullptr;
        const UniformPoolEntry& e = uniform_pool_[cache.pool_index];
        const bool current = !e.free && e.token == cache.token && cache.version == buffer.uniform_version() &&
                             e.last_frame + kUniformFrames > uniform_generation_;
        return current ? &e : nullptr;
    }

    // Uploads what the slot's buffer, offset and size ask for (size 0: up to the end) and binds it.
    void upload_uniform_slot(uint32_t slot, uint64_t epoch) {
        UniformSlot& u = uniforms_[slot];
        GlBuffer& buffer = *u.gl;
        if (u.offset > buffer.size()) return;
        const uint32_t range_size = u.size ? u.size : buffer.size() - u.offset;
        u.version = buffer.uniform_version();
        u.epoch = epoch;
        u.frame = uniform_generation_;
        if (range_size == 0 || u.offset + range_size > buffer.size()) {
            u.id = 0;
            state_->bind_uniform_buffer(int(slot), 0, 0, 0);
            return;
        }
        const bool whole = u.offset == 0 && range_size == buffer.size();
        if (const UniformPoolEntry* e = whole ? cached_upload(buffer) : nullptr) {
            u.id = e->id;
        } else {
            const UniformAllocation slice = uniform_upload(slot, buffer.uniform_data() + u.offset, range_size);
            if (u.offset == 0) buffer.uniform_upload_cache() = {slice.pool_index, slice.token, u.version};
            u.id = slice.id;
        }
        state_->bind_uniform_buffer(int(slot), u.id, 0, 0);
    }

    void sync_uniform_slots() {
        if (!state_->uniform_dirty()) return;
        state_->clear_uniform_dirty();
        uint32_t mask = uniform_active_mask_;
        if (mask == 0) return;
        const uint64_t epoch = state_->buffer_epoch();
        while (mask) {
            uint32_t slot = 0;
            while (!(mask & (1u << slot))) ++slot;
            mask &= mask - 1;
            const UniformSlot& u = uniforms_[slot];
            if (!u.gl) continue;
            if (u.frame == uniform_generation_ && u.version == u.gl->uniform_version() && u.epoch == epoch) continue;
            upload_uniform_slot(slot, epoch);
        }
    }

    bool flush_draw_state() {
        if (!pipeline_) return false;
        sync_uniform_slots();
        pipeline_->program()->sync_builtin(builtin_);
        sync_vertex_layout(*pipeline_);
        return true;
    }

    void sync_vertex_layout(const GlPipeline& p) {
        const VertexLayout* layout = p.layout();
        if (!layout) return;
        const uint64_t epoch = state_->buffer_epoch();
        if (vao_cache_epoch_ != epoch) {
            clear_vao_cache();
            vao_cache_epoch_ = epoch;
        }
        // Most consecutive draws reuse the same pipeline layout and vertex/index buffers;
        // the staged bindings did not change and the cached VAO is still bound.
        if (last_vao_valid_ && last_vao_layout_ == layout && last_vertex_binding_epoch_ == vertex_binding_epoch_ &&
            state_->current_vao() == last_vao_.vao && last_vao_.index_buffer == index_id_) {
            state_->adopt_element_buffer(index_id_);
            return;
        }
        const VaoKey key = staged_vao_key(p);
        // Consecutive groups of one model share layout, buffers and offsets; reuse the last VAO
        // entry without hashing the key again.
        if (last_vao_valid_ && last_vao_key_ == key) {
            state_->bind_vao(last_vao_.vao);
            if (bind_vao_indices(last_vao_)) {
                if (auto it = vao_cache_.find(key); it != vao_cache_.end()) it->second.index_buffer = index_id_;
            }
        } else {
            auto it = vao_cache_.find(key);
            if (it == vao_cache_.end()) it = vao_cache_.emplace(key, VaoEntry{create_vao(*layout, key), 0}).first;
            state_->bind_vao(it->second.vao);
            bind_vao_indices(it->second);
            last_vao_key_ = key;
            last_vao_ = it->second;
            last_vao_valid_ = true;
        }
        last_vao_layout_ = layout;
        last_vertex_binding_epoch_ = vertex_binding_epoch_;
        state_->check("VertexLayout");
    }

    // The layout with the vertex buffers that are set now.
    VaoKey staged_vao_key(const GlPipeline& p) const {
        VaoKey key;
        key.layout = p.layout();
        key.layout_hash = p.layout_hash();
        for (uint32_t i = 0; i < key.layout->stream_count(); ++i) {
            const VertexLayout::Stream& st = key.layout->streams()[i];
            if (st.slot >= 8) continue;
            const VertexSlot& v = vertex_[st.slot];
            const uint32_t stride = v.stride ? v.stride : st.stride;
            key.buffers[st.slot] = v.id;
            key.offsets[st.slot] = v.offset;
            key.strides[st.slot] = stride;
        }
        return key;
    }

    // Gives the bound VAO the current index buffer. True if it had another one.
    bool bind_vao_indices(VaoEntry& entry) {
        if (entry.index_buffer == index_id_) {
            state_->adopt_element_buffer(index_id_);
            return false;
        }
        state_->bind_buffer(GL_ELEMENT_ARRAY_BUFFER, index_id_);
        entry.index_buffer = index_id_;
        return true;
    }

    GLuint create_vao(const VertexLayout& layout, const VaoKey& key) {
        GLuint vao = 0;
        state_->note_call();
        state_->api().glGenVertexArrays(1, &vao);
        state_->bind_vao(vao);
        for (uint32_t i = 0; i < layout.stream_count(); ++i) {
            const uint32_t slot = layout.streams()[i].slot;
            if (slot >= 8 || !vertex_[slot].gl) continue;
            state_->bind_buffer(GL_ARRAY_BUFFER, vertex_[slot].gl->id());
            for (uint32_t a = 0; a < layout.attribute_count(); ++a) {
                const VertexAttribute& attr = layout.attributes()[a];
                if (attr.buffer_slot == slot) set_attribute_pointer(attr, key.strides[slot], key.offsets[slot]);
            }
        }
        state_->add(GlState::Counter::VertexLayouts);
        return vao;
    }

    void set_attribute_pointer(const VertexAttribute& attr, uint32_t stride, uint32_t base) {
        const GlApi& gl = state_->api();
        const bool bytes = attr.type == AttributeType::UByte || attr.type == AttributeType::UByteBGRA;
        const GLint size = attr.type == AttributeType::UByteBGRA ? 4 : GLint(attr.components);
        const GLboolean normalized = bytes || attr.normalized ? GL_TRUE : GL_FALSE;
        state_->note_call(attr.divisor != 0 ? 3 : 2);
        gl.glEnableVertexAttribArray(attr.location);
        gl.glVertexAttribPointer(attr.location, size, bytes ? GL_UNSIGNED_BYTE : GL_FLOAT, normalized, GLsizei(stride),
                                 reinterpret_cast<const void*>(uintptr_t(base + attr.offset)));
        if (attr.divisor != 0) gl.glVertexAttribDivisor(attr.location, attr.divisor);
        state_->add(GlState::Counter::VertexAttribs);
    }

    GlBuffer* to_gl_buffer(Buffer* buffer) {
        if (!buffer) return nullptr;
        const uint64_t epoch = state_->buffer_epoch();
        if (last_buffer_ == buffer && last_buffer_epoch_ == epoch) return last_gl_buffer_;
        if (buffer_type_epoch_ != epoch) {
            buffer_types_.clear();
            buffer_type_epoch_ = epoch;
        }
        GlBuffer* gl = nullptr;
        auto it = buffer_types_.find(buffer);
        if (it != buffer_types_.end()) {
            gl = it->second;
        } else {
            gl = dynamic_cast<GlBuffer*>(buffer);
            buffer_types_.emplace(buffer, gl);
        }
        last_buffer_ = buffer;
        last_gl_buffer_ = gl;
        last_buffer_epoch_ = epoch;
        return gl;
    }

    GlTexture* to_gl_texture(Texture* texture) {
        if (!texture) return nullptr;
        const uint64_t epoch = state_->texture_epoch();
        if (last_texture_ == texture && last_texture_epoch_ == epoch) return last_gl_texture_;
        if (texture_type_epoch_ != epoch) {
            texture_types_.clear();
            cube_types_.clear();
            texture_type_epoch_ = epoch;
        }
        GlTexture* gl = nullptr;
        auto it = texture_types_.find(texture);
        if (it != texture_types_.end()) {
            gl = it->second;
        } else {
            gl = dynamic_cast<GlTexture*>(texture);
            texture_types_.emplace(texture, gl);
        }
        last_texture_ = texture;
        last_gl_texture_ = gl;
        last_texture_epoch_ = epoch;
        return gl;
    }

    GlCubeTexture* to_gl_cube_texture(CubeTexture* texture) {
        if (!texture) return nullptr;
        const uint64_t epoch = state_->texture_epoch();
        if (last_cube_ == texture && last_cube_epoch_ == epoch) return last_gl_cube_;
        if (texture_type_epoch_ != epoch) {
            texture_types_.clear();
            cube_types_.clear();
            texture_type_epoch_ = epoch;
        }
        GlCubeTexture* gl = nullptr;
        auto it = cube_types_.find(texture);
        if (it != cube_types_.end()) {
            gl = it->second;
        } else {
            gl = dynamic_cast<GlCubeTexture*>(texture);
            cube_types_.emplace(texture, gl);
        }
        last_cube_ = texture;
        last_gl_cube_ = gl;
        last_cube_epoch_ = epoch;
        return gl;
    }

    void clear_vao_cache() {
        for (auto& e : vao_cache_) {
            if (e.second.vao) {
                state_->forget_vao(e.second.vao);
                state_->note_call();
                state_->api().glDeleteVertexArrays(1, &e.second.vao);
            }
        }
        vao_cache_.clear();
        last_vao_valid_ = false;
        last_vao_layout_ = nullptr;
    }

    ContextPtr context_;  // first member: goes last
    std::shared_ptr<GlState> state_;
    bool debug_ = false;
    bool profile_ = false;
    int width_ = 0, height_ = 0;
    std::unique_ptr<GlTexture> back_color_;
    std::unique_ptr<GlTexture> back_depth_;
    std::unique_ptr<GlRenderTarget> back_target_;
    GLuint dummy_vao_ = 0;
    BuiltinState builtin_;
    std::vector<UniformPoolEntry> uniform_pool_;
    std::vector<uint32_t> uniform_free_;
    uint32_t uniform_align_ = 1;
    uint64_t uniform_token_ = 0;
    uint64_t uniform_generation_ = 1;
    uint32_t uniform_active_mask_ = 0;

    RenderTarget* current_target_ = nullptr;
    Viewport viewport_;
    int scissor_x_ = 0, scissor_y_ = 0, scissor_w_ = 0, scissor_h_ = 0;
    bool scissor_enabled_ = false;
    GlPipeline* pipeline_ = nullptr;
    VertexSlot vertex_[8];
    Buffer* index_buffer_ = nullptr;
    GlBuffer* index_gl_ = nullptr;
    GLuint index_id_ = 0;
    uint64_t index_epoch_ = 0;
    Texture* textures_[16] = {};
    CubeTexture* cube_textures_[16] = {};
    GLuint texture_ids_[16] = {};
    GLuint cube_ids_[16] = {};
    uint64_t texture_epochs_[16] = {};
    SamplerDesc sampler_descs_[16];
    GLuint sampler_ids_[16] = {};
    UniformSlot uniforms_[16];
    float blend_color_[4] = {0, 0, 0, 0};
    std::unordered_map<SamplerDesc, GLuint, SamplerHash> samplers_;
    std::unordered_map<VaoKey, VaoEntry, VaoKeyHash> vao_cache_;
    VaoKey last_vao_key_;
    VaoEntry last_vao_;
    const VertexLayout* last_vao_layout_ = nullptr;
    uint64_t last_vertex_binding_epoch_ = 0;
    uint64_t vertex_binding_epoch_ = 0;
    bool last_vao_valid_ = false;
    uint64_t vao_cache_epoch_ = 0;
    std::unordered_map<Buffer*, GlBuffer*> buffer_types_;
    Buffer* last_buffer_ = nullptr;
    GlBuffer* last_gl_buffer_ = nullptr;
    uint64_t last_buffer_epoch_ = 0;
    uint64_t buffer_type_epoch_ = 0;
    std::unordered_map<Texture*, GlTexture*> texture_types_;
    std::unordered_map<CubeTexture*, GlCubeTexture*> cube_types_;
    Texture* last_texture_ = nullptr;
    GlTexture* last_gl_texture_ = nullptr;
    uint64_t last_texture_epoch_ = 0;
    CubeTexture* last_cube_ = nullptr;
    GlCubeTexture* last_gl_cube_ = nullptr;
    uint64_t last_cube_epoch_ = 0;
    uint64_t texture_type_epoch_ = 0;
    StreamPool stream_vbo_pool_;
    StreamPool stream_ibo16_pool_;
    StreamPool stream_ibo32_pool_;

    uint64_t serial_ = 0;
    Look look_ = Look::Original;
    Reflections reflections_ = Reflections::Screen;
    bool vsync_ = true;
    uint32_t max_samples_ = 1;
    bool partial_alpha_ = false;  // GL_SAMPLE_ALPHA_TO_COVERAGE is on
    GLint max_anisotropy_ = 1;
    uint64_t frames_ = 0;
    std::array<uint64_t, size_t(GlState::Counter::Count)> prof_counters_{};
};

// ---- no-op device for headless runs without a GL context ----

class NullTexture final : public Texture {
public:
    explicit NullTexture(const TextureDesc& d)
        : width_(d.width),
          height_(d.height),
          levels_(d.mip_levels ? d.mip_levels : 1),
          format_(d.format),
          rt_(d.render_target) {}
    uint32_t width(uint32_t level) const override { return mip_dim(width_, level); }
    uint32_t height(uint32_t level) const override { return mip_dim(height_, level); }
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return format_; }
    bool render_target() const override { return rt_; }
    TextureData lock(uint32_t level, LockMode) override {
        if (level >= levels_) return {};
        const size_t bytes = size_t(level_pitch(format_, width(level))) * level_rows(format_, height(level));
        if (staging_.size() < bytes) staging_.resize(bytes);
        return {staging_.data(), int(level_pitch(format_, width(level)))};
    }
    void unlock(uint32_t) override {}

private:
    uint32_t width_, height_, levels_;
    Format format_;
    bool rt_;
    std::vector<uint8_t> staging_;
};

class NullCubeTexture final : public CubeTexture {
public:
    explicit NullCubeTexture(const CubeTextureDesc& d)
        : edge_(d.edge), levels_(d.mip_levels ? d.mip_levels : 1), format_(d.format), rt_(d.render_target) {}
    uint32_t edge() const override { return edge_; }
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return format_; }
    bool render_target() const override { return rt_; }
    TextureData lock(CubeFace, uint32_t, LockMode) override {
        return {staging_.data(), int(level_pitch(format_, edge_))};
    }
    void unlock(CubeFace, uint32_t) override {}
    void build_levels() override {}

private:
    uint32_t edge_, levels_;
    Format format_;
    bool rt_;
    std::vector<uint8_t> staging_;
};

class NullBuffer final : public Buffer {
public:
    explicit NullBuffer(const BufferDesc& d) : size_(d.size), kind_(d.kind), data_(d.size, 0), index32_(d.index32) {}
    uint32_t size() const override { return size_; }
    BufferKind kind() const override { return kind_; }
    void update(uint32_t offset, const void* src, uint32_t bytes) override {
        if (offset + bytes <= data_.size()) std::memcpy(data_.data() + offset, src, bytes);
    }
    void* lock(uint32_t offset, uint32_t bytes, bool) override {
        if (offset + bytes > data_.size()) return nullptr;
        return data_.data() + offset;
    }
    void unlock() override {}
    bool index32() const { return index32_; }

private:
    uint32_t size_;
    BufferKind kind_;
    std::vector<uint8_t> data_;
    bool index32_;
};

class NullShader final : public Shader {
public:
    explicit NullShader(ShaderStage s) : stage_(s) {}
    ShaderStage stage() const override { return stage_; }

private:
    ShaderStage stage_;
};

class NullProgram final : public Program {
public:
    explicit NullProgram(ProgramDesc d) : desc_(std::move(d)) {}
    const ProgramDesc& desc() const { return desc_; }

private:
    ProgramDesc desc_;
};

class NullPipeline final : public Pipeline {
public:
    NullPipeline(const PipelineDesc& d, const NullProgram* p) : program_(p), desc_(d) {}
    const PipelineDesc& desc() const { return desc_; }
    const NullProgram* program() const { return program_; }

private:
    const NullProgram* program_;
    PipelineDesc desc_;
};

class NullRenderTarget final : public RenderTarget {
public:
    NullRenderTarget(int w, int h, Texture* color) : width_(w), height_(h), color_(color) {}
    int width() const override { return width_; }
    int height() const override { return height_; }
    Texture* color_texture() const override { return color_; }

private:
    int width_, height_;
    Texture* color_;
};

class NullQuery final : public Query {
public:
    void begin() override {}
    void end() override {}
    bool available() const override { return true; }
    uint32_t result() override { return 0; }
};

class NullDevice final : public Device {
public:
    explicit NullDevice(const DeviceDesc& desc)
        : serial_(next_device_serial()),
          width_(desc.width),
          height_(desc.height),
          look_(desc.look),
          reflections_(desc.reflections),
          back_color_(std::make_unique<NullTexture>(back_buffer_desc(width_, height_))),
          back_target_(
              std::make_unique<NullRenderTarget>(std::max(1, width_), std::max(1, height_), back_color_.get())),
          current_target_(back_target_.get()) {}
    bool begin_frame(uint32_t) override { return true; }
    void end_frame(bool) override {}
    void set_vsync(bool) override {}
    void resize(int w, int h) override {
        width_ = w;
        height_ = h;
    }
    int width() const override { return width_; }
    int height() const override { return height_; }
    uint64_t serial() const override { return serial_; }
    Backend backend() const override { return Backend::OpenGl; }
    Look look() const override { return look_; }
    Reflections reflections() const override { return reflections_; }
    uint32_t max_samples(Format) const override { return 1; }
    bool read_back_buffer(std::vector<uint8_t>&) override { return false; }
    bool save_screenshot(const std::string&) override { return false; }
    RenderTarget* back_buffer_target() const override { return back_target_.get(); }
    RenderTarget* current_target() const override { return current_target_; }
    void set_render_target(RenderTarget* t) override {
        if (t) current_target_ = t;
    }
    void set_viewport(const Viewport& v) override { viewport_ = v; }
    Viewport viewport() const override { return viewport_; }
    void set_scissor(int, int, int, int) override {}
    void set_scissor_enabled(bool) override {}
    void clear(ClearPlanes, uint32_t, double, int) override {}
    void set_blend_color(float, float, float, float) override {}
    void copy_scaled(RenderTarget*, const Viewport&, RenderTarget*) override {}
    std::unique_ptr<Texture> create_texture(const TextureDesc& d) override { return std::make_unique<NullTexture>(d); }
    std::unique_ptr<CubeTexture> create_cube_texture(const CubeTextureDesc& d) override {
        return std::make_unique<NullCubeTexture>(d);
    }
    std::unique_ptr<Buffer> create_buffer(const BufferDesc& d) override { return std::make_unique<NullBuffer>(d); }
    std::unique_ptr<Shader> create_shader(ShaderStage s, const ShaderCode&) override {
        return std::make_unique<NullShader>(s);
    }
    std::unique_ptr<Program> create_program(const ProgramDesc& d) override { return std::make_unique<NullProgram>(d); }
    std::unique_ptr<Pipeline> create_pipeline(const PipelineDesc& d) override {
        return std::make_unique<NullPipeline>(d, dynamic_cast<const NullProgram*>(d.program));
    }
    std::unique_ptr<RenderTarget> create_render_target(Texture* color, uint32_t, Texture*) override {
        auto* t = dynamic_cast<NullTexture*>(color);
        return std::make_unique<NullRenderTarget>(t ? int(t->width(0)) : width_, t ? int(t->height(0)) : height_,
                                                  color);
    }
    std::unique_ptr<RenderTarget> create_cube_render_target(CubeTexture* cube, CubeFace, uint32_t, Texture*) override {
        auto* t = dynamic_cast<NullCubeTexture*>(cube);
        return std::make_unique<NullRenderTarget>(t ? int(t->edge()) : width_, t ? int(t->edge()) : height_, nullptr);
    }
    std::unique_ptr<Query> create_query() override { return std::make_unique<NullQuery>(); }
    void bind_pipeline(Pipeline* p) override { pipeline_ = p; }
    void set_vertex_buffer(uint32_t slot, Buffer* b, uint32_t off, uint32_t stride) override {
        if (slot < 8) {
            vertex_buffers_[slot] = b;
            vertex_offsets_[slot] = off;
            vertex_strides_[slot] = stride;
        }
    }
    void set_index_buffer(Buffer* b) override { index_buffer_ = b; }
    void set_texture(uint32_t, Texture*, const SamplerDesc&) override {}
    void set_cube_texture(uint32_t, CubeTexture*, const SamplerDesc&) override {}
    void set_constant_buffer(uint32_t, Buffer*, uint32_t, uint32_t) override {}
    void bind_uniform_range(uint32_t, Buffer*, uint32_t, uint32_t) override {}
    uint32_t uniform_buffer_alignment() const override { return 256; }
    void draw(PrimitiveTopology, uint32_t, uint32_t, uint32_t) override {}
    void draw_indexed(PrimitiveTopology, uint32_t, uint32_t, int32_t, uint32_t, uint32_t) override {}
    void draw_immediate(PrimitiveTopology, uint32_t, const void*, uint32_t) override {}
    void draw_indexed_immediate(PrimitiveTopology, uint32_t, const void*, uint32_t, const void*, uint32_t,
                                bool) override {}
    StateSnapshot save_state() const override {
        StateSnapshot s;
        s.target = current_target_;
        s.viewport = viewport_;
        s.pipeline = pipeline_;
        s.index_buffer = index_buffer_;
        for (int i = 0; i < 8; ++i) {
            s.vertex_buffers[i] = vertex_buffers_[i];
            s.vertex_offsets[i] = vertex_offsets_[i];
            s.vertex_strides[i] = vertex_strides_[i];
        }
        return s;
    }
    void restore_state(const StateSnapshot& s) override {
        if (s.target) current_target_ = s.target;
        viewport_ = s.viewport;
        pipeline_ = s.pipeline;
        index_buffer_ = s.index_buffer;
        for (int i = 0; i < 8; ++i) {
            vertex_buffers_[i] = s.vertex_buffers[i];
            vertex_offsets_[i] = s.vertex_offsets[i];
            vertex_strides_[i] = s.vertex_strides[i];
        }
    }

private:
    static TextureDesc back_buffer_desc(int w, int h) {
        TextureDesc desc;
        desc.width = uint32_t(std::max(1, w));
        desc.height = uint32_t(std::max(1, h));
        desc.render_target = true;
        return desc;
    }

    uint64_t serial_ = 0;
    int width_, height_;
    Look look_;
    Reflections reflections_;
    Viewport viewport_;
    std::unique_ptr<NullTexture> back_color_;
    std::unique_ptr<NullRenderTarget> back_target_;
    RenderTarget* current_target_ = nullptr;
    Pipeline* pipeline_ = nullptr;
    Buffer* vertex_buffers_[8] = {};
    uint32_t vertex_offsets_[8] = {};
    uint32_t vertex_strides_[8] = {};
    Buffer* index_buffer_ = nullptr;
};

}  // namespace

std::unique_ptr<Device> create_device(const DeviceDesc& desc) {
    if (ContextPtr context{platform::gl_create_context(desc.window)}) {
        auto api = std::make_shared<GlApi>();
        if (api->load(platform::gl_proc_address)) {
            auto state = std::make_shared<GlState>(api);
            state->init(debug_enabled());
            return std::make_unique<GlDevice>(std::move(context), std::move(state), desc);
        }
    }
    if (!desc.allow_null) throw NoDeviceError("Kein OpenGL-3.3-Core-Kontext verfuegbar");
    log_line("Grafik: kein OpenGL-Kontext, Gerät ohne Rastern");
    return std::make_unique<NullDevice>(desc);
}

}  // namespace nfsu::render::gl
