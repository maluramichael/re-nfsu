#include "render/device.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

#include "core/file.h"
#include "core/log.h"
#include "platform/gl_context.h"
#include "render/gl/gl_resources.h"
#include "render/gl/gl_state.h"

namespace nfsu::render {
namespace {

using namespace gl;

struct BuiltinData {
    float viewport[4];
    float inv_viewport[2];
    int alpha_enabled;
    int alpha_func;
    int alpha_ref;
    int pad0, pad1, pad2;
};
static_assert(sizeof(BuiltinData) == 48, "std140 RenderBuiltin layout");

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

class GlDevice final : public Device {
public:
    GlDevice(std::shared_ptr<GlState> state, int width, int height)
        : state_(std::move(state)),
          debug_(debug_enabled()),
          profile_(profile_enabled()),
          width_(width),
          height_(height) {
        const GlApi& gl = state_->api();
        const char* version = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
        const char* renderer = reinterpret_cast<const char*>(gl.glGetString(GL_RENDERER));
        log_line("Grafik: %s (%s)", renderer ? renderer : "?", version ? version : "?");
        state_->api().glGenVertexArrays(1, &dummy_vao_);
        state_->bind_vao(dummy_vao_);
        gl.glGenBuffers(1, &builtin_ubo_);
        gl.glBindBuffer(GL_UNIFORM_BUFFER, builtin_ubo_);
        gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(BuiltinData), nullptr, GL_DYNAMIC_DRAW);
        gl.glBindBuffer(GL_UNIFORM_BUFFER, 0);
        state_->bind_uniform_buffer(15, builtin_ubo_, 0, 0);
        builtin_ = {};
        builtin_.alpha_func = static_cast<int>(CompareFunc::Always);
        create_back_buffer(width_, height_);
        current_target_ = back_target_.get();
        state_->bind_both_fbo(back_target_->fbo());
        set_viewport({0, 0, width_, height_});
        scissor_x_ = 0;
        scissor_y_ = 0;
        scissor_w_ = width_;
        scissor_h_ = height_;
        state_->set_scissor(0, 0, width_, height_);
        state_->set_scissor_enabled(false);
        flush_builtin();
    }

    ~GlDevice() override {
        if (profile_ && frames_ > 0) {
            const double f = double(frames_);
            log_line(
                "Grafikprofil: %.0f Frames, %.1f Draws/Frame, %.1f GL-Aufrufe/Frame, %.1f GL-Zustandswechsel/Frame", f,
                double(prof_draws_) / f, double(prof_calls_) / f, double(prof_changes_) / f);
        }
        for (auto& s : samplers_) state_->api().glDeleteSamplers(1, &s.second);
        samplers_.clear();
        stream_vbo_.reset();
        stream_ibo16_.reset();
        stream_ibo32_.reset();
        back_target_.reset();
        back_depth_.reset();
        back_color_.reset();
        if (builtin_ubo_) state_->api().glDeleteBuffers(1, &builtin_ubo_);
        if (dummy_vao_) state_->api().glDeleteVertexArrays(1, &dummy_vao_);
    }

    bool begin_frame(uint32_t clear_argb) override {
        set_render_target(back_target_.get());
        set_viewport({0, 0, width_, height_});
        set_scissor_enabled(false);
        clear(true, true, false, clear_argb, 1.0, 0);
        return true;
    }

    void end_frame(bool present) override {
        if (profile_) {
            ++frames_;
            prof_draws_ += state_->count(GlState::Counter::Draws);
            prof_calls_ += state_->count(GlState::Counter::Calls);
            prof_changes_ += state_->count(GlState::Counter::StateChanges);
            state_->reset_counters();
        }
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
        state_->set_color_mask(true, true, true, true);
        const bool same = dw == width_ && dh == height_;
        state_->api().glBlitFramebuffer(0, 0, width_, height_, 0, dh, dw, 0, GL_COLOR_BUFFER_BIT,
                                        same ? GL_NEAREST : GL_LINEAR);
        state_->check("Present");
        pipeline_ = nullptr;
        platform::gl_present();
    }

    void resize(int width, int height) override {
        if (width <= 0 || height <= 0) return;
        if (width == width_ && height == height_) return;
        const bool was_back = current_target_ == back_target_.get();
        width_ = width;
        height_ = height;
        create_back_buffer(width_, height_);
        if (was_back || current_target_ == nullptr) {
            current_target_ = back_target_.get();
            state_->bind_both_fbo(back_target_->fbo());
            set_viewport({0, 0, width_, height_});
            scissor_x_ = 0;
            scissor_y_ = 0;
            scissor_w_ = width_;
            scissor_h_ = height_;
            state_->set_scissor(0, 0, width_, height_);
        }
    }

    int width() const override { return width_; }
    int height() const override { return height_; }

    bool read_back_buffer(std::vector<uint8_t>& bgra) override {
        const size_t row_bytes = size_t(width_) * 4;
        std::vector<uint8_t> rgba(row_bytes * size_t(height_));
        const GLuint prev_read = state_->read_fbo();
        state_->bind_read_fbo(back_target_->fbo());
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
        const uint32_t w = uint32_t(width_), h = uint32_t(height_), row = (w * 3 + 3) & ~3u;
        if (bgra.size() != size_t(w) * h * 4) return false;
        std::vector<uint8_t> bmp(54 + size_t(row) * h);
        auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&bmp[at], &v, 4); };
        bmp[0] = 'B';
        bmp[1] = 'M';
        put32(2, uint32_t(bmp.size()));
        put32(10, 54);
        put32(14, 40);
        put32(18, w);
        put32(22, h);
        bmp[26] = 1;
        bmp[28] = 24;
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t* src = &bgra[size_t(y) * w * 4];
            uint8_t* dst = &bmp[54 + size_t(h - 1 - y) * row];
            for (uint32_t x = 0; x < w; ++x) std::memcpy(dst + x * 3, src + x * 4, 3);
        }
        return write_file(path, bmp.data(), bmp.size());
    }

    RenderTarget* back_buffer_target() const override { return back_target_.get(); }
    RenderTarget* current_target() const override { return current_target_; }

    void set_render_target(RenderTarget* target) override {
        if (!target) target = back_target_.get();
        auto* rt = dynamic_cast<GlRenderTarget*>(target);
        if (!rt) throw std::runtime_error("Fremdes Renderziel");
        current_target_ = rt;
        state_->bind_both_fbo(rt->fbo());
    }

    void set_viewport(const Viewport& vp) override {
        if (vp.width <= 0 || vp.height <= 0) return;
        viewport_ = vp;
        state_->set_viewport(vp.x, vp.y, vp.width, vp.height);
        builtin_.viewport[0] = float(vp.x);
        builtin_.viewport[1] = float(vp.y);
        builtin_.viewport[2] = float(vp.width);
        builtin_.viewport[3] = float(vp.height);
        builtin_.inv_viewport[0] = 1.0f / float(vp.width);
        builtin_.inv_viewport[1] = 1.0f / float(vp.height);
        builtin_dirty_ = true;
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

    void clear(bool color, bool depth, bool stencil, uint32_t argb, double depth_value, int stencil_value) override {
        const PipelineDesc* active = pipeline_ ? &pipeline_->desc() : nullptr;
        state_->set_color_mask(true, true, true, true);
        state_->set_depth_mask(true);
        if (color) state_->set_clear_color(argb_red(argb), argb_green(argb), argb_blue(argb), argb_alpha(argb));
        if (depth) state_->set_clear_depth(depth_value);
        if (stencil) state_->set_clear_stencil(stencil_value);
        GLbitfield mask = 0;
        if (color) mask |= GL_COLOR_BUFFER_BIT;
        if (depth) mask |= GL_DEPTH_BUFFER_BIT;
        if (stencil) mask |= GL_STENCIL_BUFFER_BIT;
        if (mask) state_->api().glClear(mask);
        if (active) {
            state_->set_color_mask(active->color_mask.r, active->color_mask.g, active->color_mask.b,
                                   active->color_mask.a);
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

    std::unique_ptr<Shader> create_shader(ShaderStage stage, const char* source) override {
        return std::make_unique<GlShader>(stage, source, state_);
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
        return std::make_unique<GlRenderTarget>(c, face, level, d, state_);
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
        if (pipeline_ == p) {
            state_->bind_uniform_buffer(15, builtin_ubo_, 0, 0);
            return;
        }
        pipeline_ = p;
        const PipelineDesc& d = p->desc();
        state_->bind_vao(p->vao());
        state_->use_program(p->program()->id());
        state_->set_depth_test(d.depth.test);
        state_->set_depth_func(gl_compare(d.depth.func));
        state_->set_depth_mask(d.depth.write);
        state_->set_blend(d.blend.enabled, gl_blend(d.blend.src), gl_blend(d.blend.dst));
        state_->set_cull(d.cull);
        state_->set_color_mask(d.color_mask.r, d.color_mask.g, d.color_mask.b, d.color_mask.a);
        const int alpha_enabled = d.alpha_test ? 1 : 0;
        const int alpha_func = static_cast<int>(d.alpha_func);
        const int alpha_ref = int(std::clamp(d.alpha_ref, 0.0f, 1.0f) * 255.0f + 0.5f);
        if (builtin_.alpha_enabled != alpha_enabled || builtin_.alpha_func != alpha_func ||
            builtin_.alpha_ref != alpha_ref) {
            builtin_.alpha_enabled = alpha_enabled;
            builtin_.alpha_func = alpha_func;
            builtin_.alpha_ref = alpha_ref;
            builtin_dirty_ = true;
        }
        state_->bind_uniform_buffer(15, builtin_ubo_, 0, 0);
        if (index_buffer_) {
            auto* ib = dynamic_cast<GlBuffer*>(index_buffer_);
            state_->bind_buffer(GL_ELEMENT_ARRAY_BUFFER, ib ? ib->id() : 0);
        }
    }

    void set_vertex_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t stride) override {
        if (slot >= 8) return;
        vertex_buffers_[slot] = buffer;
        vertex_offsets_[slot] = offset;
        vertex_strides_[slot] = stride;
        if (pipeline_) pipeline_->layout_cache().valid = false;
    }

    void set_index_buffer(Buffer* buffer) override {
        index_buffer_ = buffer;
        if (!pipeline_) return;
        auto* ib = dynamic_cast<GlBuffer*>(buffer);
        state_->bind_buffer(GL_ELEMENT_ARRAY_BUFFER, ib ? ib->id() : 0);
    }

    void set_texture(uint32_t slot, Texture* texture, const SamplerDesc& sampler) override {
        if (slot >= 16) return;
        GLuint sampler_id = 0;
        if (!(sampler_descs_[slot] == sampler && sampler_ids_[slot] != 0)) {
            sampler_descs_[slot] = sampler;
            sampler_id = get_sampler(sampler);
            sampler_ids_[slot] = sampler_id;
        } else {
            sampler_id = sampler_ids_[slot];
        }
        textures_[slot] = texture;
        cube_textures_[slot] = nullptr;
        auto* tex = dynamic_cast<GlTexture*>(texture);
        state_->bind_texture_unit(int(slot), GL_TEXTURE_2D, tex ? tex->id() : 0);
        state_->bind_sampler(int(slot), sampler_id);
    }

    void set_cube_texture(uint32_t slot, CubeTexture* texture, const SamplerDesc& sampler) override {
        if (slot >= 16) return;
        GLuint sampler_id = 0;
        if (!(sampler_descs_[slot] == sampler && sampler_ids_[slot] != 0)) {
            sampler_descs_[slot] = sampler;
            sampler_id = get_sampler(sampler);
            sampler_ids_[slot] = sampler_id;
        } else {
            sampler_id = sampler_ids_[slot];
        }
        textures_[slot] = nullptr;
        cube_textures_[slot] = texture;
        auto* tex = dynamic_cast<GlCubeTexture*>(texture);
        state_->bind_texture_unit(int(slot), GL_TEXTURE_CUBE_MAP, tex ? tex->id() : 0);
        state_->bind_sampler(slot, sampler_id);
    }

    void set_constant_buffer(uint32_t slot, Buffer* buffer, uint32_t offset, uint32_t size) override {
        if (slot >= 16) return;
        uniform_buffers_[slot] = buffer;
        uniform_offsets_[slot] = offset;
        uniform_sizes_[slot] = size;
        auto* b = dynamic_cast<GlBuffer*>(buffer);
        state_->bind_uniform_buffer(int(slot), b ? b->id() : 0, offset, size);
    }

    void draw(PrimitiveTopology topology, uint32_t first_vertex, uint32_t vertex_count,
              uint32_t instance_count) override {
        if (instance_count == 0 || vertex_count == 0) return;
        if (!flush_draw_state()) return;
        if (instance_count > 1)
            state_->api().glDrawArraysInstanced(gl_primitive(topology), GLint(first_vertex), GLsizei(vertex_count),
                                                GLsizei(instance_count));
        else
            state_->api().glDrawArrays(gl_primitive(topology), GLint(first_vertex), GLsizei(vertex_count));
        state_->add(GlState::Counter::Draws);
        state_->check("Draw");
    }

    void draw_indexed(PrimitiveTopology topology, uint32_t index_count, uint32_t first_index, int32_t base_vertex,
                      uint32_t instance_count) override {
        if (instance_count == 0 || index_count == 0) return;
        if (!flush_draw_state(base_vertex)) return;
        auto* ib = dynamic_cast<GlBuffer*>(index_buffer_);
        if (!ib) return;
        const bool index32 = ib->index32();
        const GLenum type = index32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
        const uintptr_t byte_offset = uintptr_t(first_index) * (index32 ? 4u : 2u);
        const void* ptr = reinterpret_cast<const void*>(byte_offset);
        if (instance_count > 1)
            state_->api().glDrawElementsInstanced(gl_primitive(topology), GLsizei(index_count), type, ptr,
                                                  GLsizei(instance_count));
        else
            state_->api().glDrawElements(gl_primitive(topology), GLsizei(index_count), type, ptr);
        state_->add(GlState::Counter::Draws);
        state_->check("DrawIndexed");
    }

    void draw_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices, uint32_t stride,
                        uint32_t instance_count) override {
        if (!pipeline_ || vertex_count == 0 || stride == 0) return;
        const uint32_t bytes = vertex_count * stride;
        ensure_stream_vbo(bytes);
        const GLuint prev = state_->array_buffer();
        state_->bind_buffer(GL_ARRAY_BUFFER, stream_vbo_->id());
        state_->api().glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(bytes), vertices, GL_STREAM_DRAW);
        state_->bind_buffer(GL_ARRAY_BUFFER, prev);
        Buffer* prev_vb = vertex_buffers_[0];
        const uint32_t prev_off = vertex_offsets_[0];
        const uint32_t prev_stride = vertex_strides_[0];
        vertex_buffers_[0] = stream_vbo_.get();
        vertex_offsets_[0] = 0;
        vertex_strides_[0] = stride;
        pipeline_->layout_cache().valid = false;
        draw(topology, 0, vertex_count, instance_count);
        vertex_buffers_[0] = prev_vb;
        vertex_offsets_[0] = prev_off;
        vertex_strides_[0] = prev_stride;
        pipeline_->layout_cache().valid = false;
    }

    void draw_indexed_immediate(PrimitiveTopology topology, uint32_t vertex_count, const void* vertices,
                                uint32_t stride, const void* indices, uint32_t index_count, bool index32) override {
        if (!pipeline_ || vertex_count == 0 || index_count == 0 || stride == 0) return;
        const uint32_t vbytes = vertex_count * stride;
        const uint32_t ibytes = index_count * (index32 ? 4u : 2u);
        ensure_stream_vbo(vbytes);
        std::unique_ptr<GlBuffer>& ibuf_slot = index32 ? stream_ibo32_ : stream_ibo16_;
        if (!ibuf_slot || ibuf_slot->size() < ibytes) {
            ibuf_slot = std::make_unique<GlBuffer>(
                BufferDesc{std::max(ibytes, 4096u), BufferKind::Index, BufferUsage::Dynamic, index32}, state_);
        }
        GlBuffer* ibuf = ibuf_slot.get();
        {
            const GLuint prev = state_->array_buffer();
            state_->bind_buffer(GL_ARRAY_BUFFER, stream_vbo_->id());
            state_->api().glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vbytes), vertices, GL_STREAM_DRAW);
            state_->bind_buffer(GL_ARRAY_BUFFER, prev);
        }
        {
            const GLuint prev = state_->array_buffer();
            state_->bind_buffer(GL_ARRAY_BUFFER, ibuf->id());
            state_->api().glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(ibytes), indices);
            state_->bind_buffer(GL_ARRAY_BUFFER, prev);
        }
        Buffer* prev_vb = vertex_buffers_[0];
        const uint32_t prev_off = vertex_offsets_[0];
        const uint32_t prev_stride = vertex_strides_[0];
        Buffer* prev_ib = index_buffer_;
        vertex_buffers_[0] = stream_vbo_.get();
        vertex_offsets_[0] = 0;
        vertex_strides_[0] = stride;
        pipeline_->layout_cache().valid = false;
        set_index_buffer(ibuf);
        draw_indexed(topology, index_count, 0, 0, 1);
        vertex_buffers_[0] = prev_vb;
        vertex_offsets_[0] = prev_off;
        vertex_strides_[0] = prev_stride;
        pipeline_->layout_cache().valid = false;
        set_index_buffer(prev_ib);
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
            s.vertex_buffers[i] = vertex_buffers_[i];
            s.vertex_offsets[i] = vertex_offsets_[i];
            s.vertex_strides[i] = vertex_strides_[i];
        }
        s.index_buffer = index_buffer_;
        for (int i = 0; i < 16; ++i) {
            s.textures[i] = textures_[i];
            s.cube_textures[i] = cube_textures_[i];
            s.sampler_descs[i] = sampler_descs_[i];
            s.uniform_buffers[i] = uniform_buffers_[i];
            s.uniform_offsets[i] = uniform_offsets_[i];
            s.uniform_sizes[i] = uniform_sizes_[i];
        }
        for (int i = 0; i < 4; ++i) s.blend_color[i] = blend_color_[i];
        return s;
    }

    void restore_state(const StateSnapshot& s) override {
        set_render_target(s.target);
        set_viewport(s.viewport);
        set_scissor(s.scissor_x, s.scissor_y, s.scissor_w, s.scissor_h);
        set_scissor_enabled(s.scissor_enabled);
        set_blend_color(s.blend_color[0], s.blend_color[1], s.blend_color[2], s.blend_color[3]);
        pipeline_ = nullptr;
        bind_pipeline(s.pipeline);
        for (int i = 0; i < 8; ++i)
            set_vertex_buffer(uint32_t(i), s.vertex_buffers[i], s.vertex_offsets[i], s.vertex_strides[i]);
        set_index_buffer(s.index_buffer);
        for (int i = 0; i < 16; ++i) {
            if (s.cube_textures[i])
                set_cube_texture(uint32_t(i), s.cube_textures[i], s.sampler_descs[i]);
            else
                set_texture(uint32_t(i), s.textures[i], s.sampler_descs[i]);
            if (i != 15)
                set_constant_buffer(uint32_t(i), s.uniform_buffers[i], s.uniform_offsets[i], s.uniform_sizes[i]);
        }
    }

private:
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
        cd.format = Format::RGBA8;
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
        samplers_.emplace(d, id);
        return id;
    }

    void flush_builtin() {
        if (!builtin_dirty_) return;
        const GlApi& gl = state_->api();
        gl.glBindBuffer(GL_UNIFORM_BUFFER, builtin_ubo_);
        gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(BuiltinData), &builtin_);
        gl.glBindBuffer(GL_UNIFORM_BUFFER, 0);
        builtin_dirty_ = false;
    }

    bool flush_draw_state(int32_t base_vertex = 0) {
        if (!pipeline_) return false;
        flush_builtin();
        sync_vertex_layout(*pipeline_, base_vertex);
        return true;
    }

    void sync_vertex_layout(GlPipeline& p, int32_t base_vertex) {
        const VertexLayout* layout = p.layout();
        if (!layout) return;
        const uint64_t epoch = state_->buffer_epoch();
        GlPipeline::LayoutCache& cache = p.layout_cache();
        uint32_t effective_offsets[8] = {};
        uint32_t effective_strides[8] = {};
        for (uint32_t i = 0; i < layout->stream_count(); ++i) {
            const VertexLayout::Stream& st = layout->streams()[i];
            if (st.slot >= 8) continue;
            effective_strides[st.slot] = vertex_strides_[st.slot] ? vertex_strides_[st.slot] : st.stride;
            effective_offsets[st.slot] = uint32_t(int64_t(vertex_offsets_[st.slot]) +
                                                  int64_t(base_vertex) * int64_t(effective_strides[st.slot]));
        }
        bool same = cache.valid && cache.epoch == epoch && linear_extra_ok(cache, base_vertex);
        if (same) {
            for (int i = 0; i < 8; ++i) {
                GLuint id = 0;
                if (auto* b = dynamic_cast<GlBuffer*>(vertex_buffers_[i])) id = b->id();
                if (cache.buffers[i] != id || cache.offsets[i] != effective_offsets[i] ||
                    cache.strides[i] != effective_strides[i]) {
                    same = false;
                    break;
                }
            }
        }
        if (same) return;
        state_->bind_vao(p.vao());
        const GlApi& gl = state_->api();
        for (uint32_t i = 0; i < layout->stream_count(); ++i) {
            const VertexLayout::Stream& st = layout->streams()[i];
            if (st.slot >= 8) continue;
            auto* vb = dynamic_cast<GlBuffer*>(vertex_buffers_[st.slot]);
            if (!vb) continue;
            state_->bind_buffer(GL_ARRAY_BUFFER, vb->id());
            const uint32_t stride = effective_strides[st.slot];
            const uint32_t base = effective_offsets[st.slot];
            const uint32_t n = layout->attribute_count();
            for (uint32_t a = 0; a < n; ++a) {
                const VertexAttribute& attr = layout->attributes()[a];
                if (attr.buffer_slot != st.slot) continue;
                GLenum type = GL_FLOAT;
                GLint size = GLint(attr.components);
                GLboolean normalized = attr.normalized ? GL_TRUE : GL_FALSE;
                if (attr.type == AttributeType::UByte || attr.type == AttributeType::UByteBGRA) {
                    type = GL_UNSIGNED_BYTE;
                    normalized = GL_TRUE;
                    if (attr.type == AttributeType::UByteBGRA) size = 4;
                }
                gl.glEnableVertexAttribArray(attr.location);
                gl.glVertexAttribPointer(attr.location, size, type, normalized, GLsizei(stride),
                                         reinterpret_cast<const void*>(uintptr_t(base + attr.offset)));
            }
        }
        cache.valid = true;
        cache.epoch = epoch;
        cache.base_vertex = base_vertex;
        for (int i = 0; i < 8; ++i) {
            GLuint id = 0;
            if (auto* b = dynamic_cast<GlBuffer*>(vertex_buffers_[i])) id = b->id();
            cache.buffers[i] = id;
            cache.offsets[i] = effective_offsets[i];
            cache.strides[i] = effective_strides[i];
        }
        state_->check("VertexLayout");
    }

    bool linear_extra_ok(const GlPipeline::LayoutCache& cache, int32_t base_vertex) const {
        return cache.base_vertex == base_vertex;
    }

    void ensure_stream_vbo(uint32_t bytes) {
        if (!stream_vbo_) {
            const uint32_t cap = std::max(bytes, 65536u);
            stream_vbo_ =
                std::make_unique<GlBuffer>(BufferDesc{cap, BufferKind::Vertex, BufferUsage::Dynamic, false}, state_);
        }
    }

    std::shared_ptr<GlState> state_;
    bool debug_ = false;
    bool profile_ = false;
    int width_ = 0, height_ = 0;
    std::unique_ptr<GlTexture> back_color_;
    std::unique_ptr<GlTexture> back_depth_;
    std::unique_ptr<GlRenderTarget> back_target_;
    GLuint dummy_vao_ = 0;
    GLuint builtin_ubo_ = 0;
    BuiltinData builtin_{};
    bool builtin_dirty_ = false;

    RenderTarget* current_target_ = nullptr;
    Viewport viewport_;
    int scissor_x_ = 0, scissor_y_ = 0, scissor_w_ = 0, scissor_h_ = 0;
    bool scissor_enabled_ = false;
    GlPipeline* pipeline_ = nullptr;
    Buffer* vertex_buffers_[8] = {};
    uint32_t vertex_offsets_[8] = {};
    uint32_t vertex_strides_[8] = {};
    Buffer* index_buffer_ = nullptr;
    Texture* textures_[16] = {};
    CubeTexture* cube_textures_[16] = {};
    SamplerDesc sampler_descs_[16];
    GLuint sampler_ids_[16] = {};
    Buffer* uniform_buffers_[16] = {};
    uint32_t uniform_offsets_[16] = {};
    uint32_t uniform_sizes_[16] = {};
    float blend_color_[4] = {0, 0, 0, 0};
    std::unordered_map<SamplerDesc, GLuint, SamplerHash> samplers_;
    std::unique_ptr<GlBuffer> stream_vbo_;
    std::unique_ptr<GlBuffer> stream_ibo16_;
    std::unique_ptr<GlBuffer> stream_ibo32_;

    uint64_t frames_ = 0;
    uint64_t prof_draws_ = 0, prof_calls_ = 0, prof_changes_ = 0;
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
    TextureData lock(uint32_t level, bool) override {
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
    TextureData lock(CubeFace, uint32_t, bool) override { return {staging_.data(), int(level_pitch(format_, edge_))}; }
    void unlock(CubeFace, uint32_t) override {}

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
    NullShader(ShaderStage s, const char* src) : stage_(s), src_(src ? src : "") {}
    ShaderStage stage() const override { return stage_; }
    const std::string& source() const { return src_; }

private:
    ShaderStage stage_;
    std::string src_;
};

class NullProgram final : public Program {
public:
    explicit NullProgram(const ProgramDesc& d) : desc_(d) {}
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
    explicit NullDevice(int w, int h) : width_(w), height_(h) {
        TextureDesc cd;
        cd.width = uint32_t(std::max(1, w));
        cd.height = uint32_t(std::max(1, h));
        cd.render_target = true;
        back_color_ = std::make_unique<NullTexture>(cd);
        back_target_ = std::make_unique<NullRenderTarget>(std::max(1, w), std::max(1, h), back_color_.get());
        current_target_ = back_target_.get();
    }
    bool begin_frame(uint32_t) override { return true; }
    void end_frame(bool) override {}
    void resize(int w, int h) override {
        width_ = w;
        height_ = h;
    }
    int width() const override { return width_; }
    int height() const override { return height_; }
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
    void clear(bool, bool, bool, uint32_t, double, int) override {}
    void set_blend_color(float, float, float, float) override {}
    std::unique_ptr<Texture> create_texture(const TextureDesc& d) override { return std::make_unique<NullTexture>(d); }
    std::unique_ptr<CubeTexture> create_cube_texture(const CubeTextureDesc& d) override {
        return std::make_unique<NullCubeTexture>(d);
    }
    std::unique_ptr<Buffer> create_buffer(const BufferDesc& d) override { return std::make_unique<NullBuffer>(d); }
    std::unique_ptr<Shader> create_shader(ShaderStage s, const char* src) override {
        return std::make_unique<NullShader>(s, src);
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
    void draw(PrimitiveTopology, uint32_t, uint32_t, uint32_t) override {}
    void draw_indexed(PrimitiveTopology, uint32_t, uint32_t, int32_t, uint32_t) override {}
    void draw_immediate(PrimitiveTopology, uint32_t, const void*, uint32_t, uint32_t) override {}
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
    int width_, height_;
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

std::unique_ptr<Device> create_device(bool allow_null) {
    const platform::GlContextInfo info = platform::current_gl_context();
    if (info.available) {
        auto api = std::make_shared<GlApi>();
        if (api->load(platform::gl_proc_address)) {
            auto state = std::make_shared<GlState>(api);
            state->init(debug_enabled());
            const int w = info.drawable_width > 0 ? info.drawable_width : 640;
            const int h = info.drawable_height > 0 ? info.drawable_height : 480;
            return std::make_unique<GlDevice>(state, w, h);
        }
    }
    if (allow_null) {
        log_line("Grafik: kein OpenGL-Kontext, Gerät ohne Rastern");
        return std::make_unique<NullDevice>(info.drawable_width > 0 ? info.drawable_width : 640,
                                            info.drawable_height > 0 ? info.drawable_height : 480);
    }
    throw std::runtime_error("Kein OpenGL-4.1-Core-Kontext verfuegbar");
}

}  // namespace nfsu::render
