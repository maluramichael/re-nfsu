#include "render/gl/gl_resources.h"

#include <algorithm>
#include <cstring>

#include "core/log.h"

namespace nfsu::render::gl {
namespace {

// Binds a texture to the active unit and puts the previous one back at the end of the scope.
class TextureBindingGuard {
public:
    TextureBindingGuard(std::shared_ptr<GlState> state, GLenum target, GLuint id)
        : state_(std::move(state)),
          target_(target),
          unit_(state_->active_texture_unit()),
          previous_(state_->texture_binding(unit_, target)) {
        state_->bind_texture_unit(unit_, target_, id);
    }
    ~TextureBindingGuard() { state_->bind_texture_unit(unit_, target_, previous_); }
    TextureBindingGuard(const TextureBindingGuard&) = delete;
    TextureBindingGuard& operator=(const TextureBindingGuard&) = delete;
    TextureBindingGuard(TextureBindingGuard&&) = delete;
    TextureBindingGuard& operator=(TextureBindingGuard&&) = delete;

private:
    std::shared_ptr<GlState> state_;
    GLenum target_;
    int unit_;
    GLuint previous_;
};

struct LevelImage {
    GLuint texture = 0;
    GLenum target = GL_TEXTURE_2D;
    uint32_t level = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    Format format = Format::Unknown;
};

void read_level_into(const std::shared_ptr<GlState>& state, const LevelImage& image, void* out) {
    const GlFormatInfo info = format_info(image.format);
    const size_t pixels = size_t(image.width) * image.height;
    if (info.compressed || info.depth) return;
    GLuint fbo = 0;
    state->api().glGenFramebuffers(1, &fbo);
    const GLuint prev_draw = state->draw_fbo();
    const GLuint prev_read = state->read_fbo();
    state->bind_both_fbo(fbo);
    state->api().glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, image.target, image.texture,
                                        GLint(image.level));
    const GLuint draw = GL_COLOR_ATTACHMENT0;
    state->api().glDrawBuffers(1, &draw);
    std::vector<uint8_t> rgba(pixels * 4);
    state->api().glPixelStorei(GL_PACK_ALIGNMENT, 1);
    state->api().glReadPixels(0, 0, GLsizei(image.width), GLsizei(image.height), GL_RGBA, GL_UNSIGNED_BYTE,
                              rgba.data());
    state->api().glPixelStorei(GL_PACK_ALIGNMENT, 4);
    state->bind_draw_fbo(prev_draw);
    state->bind_read_fbo(prev_read);
    state->api().glDeleteFramebuffers(1, &fbo);
    state->forget_fbo(fbo);
    if (image.format == Format::BGRA8 || image.format == Format::BGRX8) {
        uint8_t* dst = static_cast<uint8_t*>(out);
        for (size_t i = 0; i < pixels; ++i) {
            dst[i * 4 + 0] = rgba[i * 4 + 2];
            dst[i * 4 + 1] = rgba[i * 4 + 1];
            dst[i * 4 + 2] = rgba[i * 4 + 0];
            dst[i * 4 + 3] = info.opaque_alpha ? 255 : rgba[i * 4 + 3];
        }
    }
}

}  // namespace

// ---- GlTexture ----

GlTexture::GlTexture(const TextureDesc& desc, std::shared_ptr<GlState> state)
    : GlLiveResource(std::move(state)),
      width_(desc.width),
      height_(desc.height),
      levels_(desc.mip_levels == 0 ? full_chain(desc.width, desc.height) : desc.mip_levels),
      samples_(desc.samples),
      format_(desc.format),
      render_target_(desc.render_target) {
    track_live(static_cast<Texture*>(this));
    if (levels_ == 0) levels_ = 1;
    staging_.resize(levels_);
    locked_ = std::vector<bool>(levels_);
    readonly_ = std::vector<bool>(levels_);
    filled_ = std::vector<bool>(levels_);

    gl_state()->api().glGenTextures(1, &id_);
    if (samples_ > 1) {
        allocate_samples();
        return;
    }
    const TextureBindingGuard guard(gl_state(), GL_TEXTURE_2D, id_);
    const GlApi& gl = gl_state()->api();
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, GLint(levels_ - 1));
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const GlFormatInfo info = format_info(format_);
    if (info.opaque_alpha) gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
    if (render_target_ || info.depth) {
        for (uint32_t l = 0; l < levels_; ++l) {
            allocate_level(l, nullptr);
            filled_[l] = true;
        }
    }
    gl_state()->check("CreateTexture");
}

GlTexture::~GlTexture() {
    if (id_) {
        gl_state()->forget_texture(id_);
        gl_state()->api().glDeleteTextures(1, &id_);
    }
}

uint32_t GlTexture::width(uint32_t level) const {
    return mip_dim(width_, level);
}
uint32_t GlTexture::height(uint32_t level) const {
    return mip_dim(height_, level);
}

void GlTexture::allocate_samples() {
    const GlApi& gl = gl_state()->api();
    gl.glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, id_);  // a binding of its own, beside the one GlState remembers
    gl.glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, GLsizei(samples_), format_info(format_).internal,
                               GLsizei(width_), GLsizei(height_), GL_TRUE);
    gl.glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
    gl_state()->check("CreateTexture multisampled");
}

void GlTexture::allocate_level(uint32_t level, const void* data) {
    const GlApi& gl = gl_state()->api();
    const uint32_t w = width(level), h = height(level);
    const GlFormatInfo info = format_info(format_);
    if (info.compressed) {
        const size_t size = size_t(level_pitch(format_, w)) * level_rows(format_, h);
        std::vector<uint8_t> zero;
        if (!data) zero.assign(size, 0);
        gl.glCompressedTexImage2D(GL_TEXTURE_2D, GLint(level), info.compressed_internal, GLsizei(w), GLsizei(h), 0,
                                  GLsizei(size), data ? data : zero.data());
    } else if (info.depth) {
        gl.glTexImage2D(GL_TEXTURE_2D, GLint(level), GLint(info.internal), GLsizei(w), GLsizei(h), 0, info.format,
                        info.type, nullptr);
    } else if (!data) {
        gl.glTexImage2D(GL_TEXTURE_2D, GLint(level), GLint(info.internal), GLsizei(w), GLsizei(h), 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, nullptr);
    } else {
        gl.glTexImage2D(GL_TEXTURE_2D, GLint(level), GLint(info.internal), GLsizei(w), GLsizei(h), 0, info.format,
                        info.type, data);
    }
}

void GlTexture::update_level(uint32_t level, const void* data) {
    const GlApi& gl = gl_state()->api();
    const uint32_t w = width(level), h = height(level);
    const GlFormatInfo info = format_info(format_);
    if (info.compressed) {
        const size_t size = size_t(level_pitch(format_, w)) * level_rows(format_, h);
        gl.glCompressedTexSubImage2D(GL_TEXTURE_2D, GLint(level), 0, 0, GLsizei(w), GLsizei(h),
                                     info.compressed_internal, GLsizei(size), data);
    } else {
        gl.glTexSubImage2D(GL_TEXTURE_2D, GLint(level), 0, 0, GLsizei(w), GLsizei(h), info.format, info.type, data);
    }
}

void GlTexture::read_level(uint32_t level, void* data) {
    read_level_into(gl_state(), {id_, GL_TEXTURE_2D, level, width(level), height(level), format_}, data);
}

TextureData GlTexture::lock(uint32_t level, LockMode mode) {
    const bool read_only = mode == LockMode::Read;
    if (samples_ > 1 || level >= levels_ || locked_[level]) return {};
    const uint32_t w = width(level), h = height(level);
    const uint32_t pitch = level_pitch(format_, w);
    const size_t bytes = size_t(pitch) * level_rows(format_, h);
    if (staging_[level].size() != bytes) staging_[level].resize(bytes);
    std::fill(staging_[level].begin(), staging_[level].end(), uint8_t{0});
    locked_[level] = true;
    readonly_[level] = read_only;
    if (read_only) {
        const GlApi& gl = gl_state()->api();
        const TextureBindingGuard guard(gl_state(), GL_TEXTURE_2D, id_);
        gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
        read_level(level, staging_[level].data());
        gl.glPixelStorei(GL_PACK_ALIGNMENT, 4);
        gl_state()->check("LockRect");
    }
    return {staging_[level].data(), int(pitch)};
}

void GlTexture::unlock(uint32_t level) {
    if (level >= levels_ || !locked_[level]) return;
    if (!readonly_[level]) {
        const TextureBindingGuard guard(gl_state(), GL_TEXTURE_2D, id_);
        gl_state()->api().glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (filled_[level])
            update_level(level, staging_[level].data());
        else {
            allocate_level(level, staging_[level].data());
            filled_[level] = true;
        }
        gl_state()->api().glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl_state()->check("UnlockRect");
    }
    locked_[level] = false;
}

// ---- GlCubeTexture ----

GlCubeTexture::GlCubeTexture(const CubeTextureDesc& desc, std::shared_ptr<GlState> state)
    : GlLiveResource(std::move(state)),
      edge_(desc.edge),
      levels_(desc.mip_levels == 0 ? full_chain(desc.edge, desc.edge) : desc.mip_levels),
      format_(desc.format),
      render_target_(desc.render_target) {
    track_live(static_cast<CubeTexture*>(this));
    if (levels_ == 0) levels_ = 1;
    staging_.resize(size_t(6) * levels_);
    locked_.assign(size_t(6) * levels_, false);
    readonly_.assign(size_t(6) * levels_, false);

    gl_state()->api().glGenTextures(1, &id_);
    const TextureBindingGuard guard(gl_state(), GL_TEXTURE_CUBE_MAP, id_);
    const GlApi& gl = gl_state()->api();
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_BASE_LEVEL, 0);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, GLint(levels_ - 1));
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_REPEAT);
    const GlFormatInfo info = format_info(format_);
    if (info.opaque_alpha) gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_SWIZZLE_A, GL_ONE);
    for (int face = 0; face < 6; ++face) {
        for (uint32_t l = 0; l < levels_; ++l) {
            const uint32_t d = mip_dim(edge_, l);
            const GLenum target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + GLenum(face);
            if (info.compressed) {
                const size_t size = size_t(level_pitch(format_, d)) * level_rows(format_, d);
                std::vector<uint8_t> zero(size, 0);
                gl.glCompressedTexImage2D(target, GLint(l), info.compressed_internal, GLsizei(d), GLsizei(d), 0,
                                          GLsizei(size), zero.data());
            } else {
                gl.glTexImage2D(target, GLint(l), GLint(info.internal), GLsizei(d), GLsizei(d), 0, GL_RGBA,
                                GL_UNSIGNED_BYTE, nullptr);
            }
        }
    }
    gl_state()->check("CreateCubeTexture");
}

GlCubeTexture::~GlCubeTexture() {
    if (id_) {
        gl_state()->forget_texture(id_);
        gl_state()->api().glDeleteTextures(1, &id_);
    }
}

void GlCubeTexture::build_levels() {
    const TextureBindingGuard guard(gl_state(), GL_TEXTURE_CUBE_MAP, id_);
    gl_state()->api().glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
}

TextureData GlCubeTexture::lock(CubeFace face, uint32_t level, LockMode mode) {
    const bool read_only = mode == LockMode::Read;
    if (level >= levels_) return {};
    const size_t idx = size_t(face) * levels_ + level;
    if (locked_[idx]) return {};
    const uint32_t d = mip_dim(edge_, level);
    const uint32_t pitch = level_pitch(format_, d);
    const size_t bytes = size_t(pitch) * level_rows(format_, d);
    if (staging_[idx].size() != bytes) staging_[idx].resize(bytes);
    std::fill(staging_[idx].begin(), staging_[idx].end(), uint8_t{0});
    locked_[idx] = true;
    readonly_[idx] = read_only;
    if (read_only) read_level_into(gl_state(), {id_, target(face), level, d, d, format_}, staging_[idx].data());
    return {staging_[idx].data(), int(pitch)};
}

void GlCubeTexture::unlock(CubeFace face, uint32_t level) {
    if (level >= levels_) return;
    const size_t idx = size_t(face) * levels_ + level;
    if (!locked_[idx]) return;
    if (!readonly_[idx]) {
        const TextureBindingGuard guard(gl_state(), GL_TEXTURE_CUBE_MAP, id_);
        const GlApi& gl = gl_state()->api();
        const uint32_t d = mip_dim(edge_, level);
        const GlFormatInfo info = format_info(format_);
        const GLenum target_face = target(face);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (info.compressed) {
            const size_t size = size_t(level_pitch(format_, d)) * level_rows(format_, d);
            gl.glCompressedTexSubImage2D(target_face, GLint(level), 0, 0, GLsizei(d), GLsizei(d),
                                         info.compressed_internal, GLsizei(size), staging_[idx].data());
        } else {
            gl.glTexSubImage2D(target_face, GLint(level), 0, 0, GLsizei(d), GLsizei(d), info.format, info.type,
                               staging_[idx].data());
        }
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl_state()->check("CubeUnlock");
    }
    locked_[idx] = false;
}

// ---- GlBuffer ----

GlBuffer::GlBuffer(const BufferDesc& desc, std::shared_ptr<GlState> state)
    : GlLiveResource(std::move(state)), size_(desc.size), kind_(desc.kind), usage_(desc.usage), index32_(desc.index32) {
    track_live(static_cast<Buffer*>(this));
    if (kind_ == BufferKind::Uniform) {
        // Uniform buffers keep a CPU shadow; the device streams them through its shared arena.
        uniform_shadow_.assign(size_, 0);
        return;
    }
    gl_state()->note_call();
    gl_state()->api().glGenBuffers(1, &id_);
    const uint32_t prev = gl_state()->array_buffer();
    gl_state()->bind_buffer(GL_ARRAY_BUFFER, id_);
    gl_state()->note_call();
    gl_state()->api().glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(size_), nullptr,
                                   usage_ == BufferUsage::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    gl_state()->bind_buffer(GL_ARRAY_BUFFER, prev);
    gl_state()->check("CreateBuffer");
}

GlBuffer::~GlBuffer() {
    if (id_) {
        gl_state()->forget_buffer(id_);
        gl_state()->note_call();
        gl_state()->api().glDeleteBuffers(1, &id_);
    }
}

void GlBuffer::update(uint32_t offset, const void* data, uint32_t bytes) {
    if (bytes == 0 || offset + bytes > size_) return;
    if (kind_ == BufferKind::Uniform) {
        if (uniform_shadow_.size() != size_) uniform_shadow_.assign(size_, 0);
        const uint8_t* src = static_cast<const uint8_t*>(data);
        if (std::memcmp(uniform_shadow_.data() + offset, src, bytes) == 0) return;
        std::memcpy(uniform_shadow_.data() + offset, src, bytes);
        ++uniform_version_;
        gl_state()->note_uniform_update();
        return;
    }
    const uint32_t prev = gl_state()->array_buffer();
    gl_state()->bind_buffer(GL_ARRAY_BUFFER, id_);
    gl_state()->note_call();
    gl_state()->api().glBufferSubData(GL_ARRAY_BUFFER, GLintptr(offset), GLsizeiptr(bytes), data);
    gl_state()->bind_buffer(GL_ARRAY_BUFFER, prev);
    gl_state()->check("BufferUpdate");
}

void* GlBuffer::lock(uint32_t offset, uint32_t bytes, bool) {
    if (locked_) return nullptr;
    if (bytes == 0) bytes = size_ - offset;
    if (offset + bytes > size_) return nullptr;
    if (staging_.size() != bytes) staging_.resize(bytes);
    std::fill(staging_.begin(), staging_.end(), uint8_t{0});
    lock_offset_ = offset;
    lock_size_ = bytes;
    locked_ = true;
    return staging_.data();
}

void GlBuffer::unlock() {
    if (!locked_) return;
    update(lock_offset_, staging_.data(), lock_size_);
    locked_ = false;
}

// ---- GlPipeline ----

GlPipeline::GlPipeline(const PipelineDesc& desc, GlProgram* program, const std::shared_ptr<GlState>& state)
    : GlLiveResource(state), program_(program), desc_(desc) {
    track_live(static_cast<Pipeline*>(this));
    // Fingerprint of the layout shape: vertex buffers and offsets are added to the VAO cache key by the
    // device, so identical layouts share cached VAOs and a reused layout address cannot alias.
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    if (desc_.layout) {
        mix(desc_.layout->attribute_count());
        for (uint32_t i = 0; i < desc_.layout->attribute_count(); ++i) {
            const VertexAttribute& a = desc_.layout->attributes()[i];
            mix(a.location);
            mix(a.buffer_slot);
            mix(a.offset);
            mix(a.components);
            mix(static_cast<uint64_t>(a.type));
            mix(a.normalized ? 1u : 0u);
            mix(a.divisor);
        }
        mix(desc_.layout->stream_count());
        for (uint32_t i = 0; i < desc_.layout->stream_count(); ++i) {
            const VertexLayout::Stream& s = desc_.layout->streams()[i];
            mix(s.slot);
            mix(s.stride);
        }
    }
    layout_hash_ = h;
}

// ---- GlRenderTarget ----

GlRenderTarget::GlRenderTarget(GlTexture* color, uint32_t level, GlTexture* depth, std::shared_ptr<GlState> state)
    : GlLiveResource(std::move(state)),
      width_(int(color ? color->width(level) : 0)),
      height_(int(color ? color->height(level) : 0)),
      color_(color) {
    track_live(static_cast<RenderTarget*>(this));
    create_attachments({color ? color->target() : GL_TEXTURE_2D, color ? color->id() : 0, level}, depth);
}

GlRenderTarget::GlRenderTarget(const CubeLevel& color, GlTexture* depth, std::shared_ptr<GlState> state)
    : GlLiveResource(std::move(state)),
      width_(color.cube ? int(mip_dim(color.cube->edge(), color.level)) : 0),
      height_(width_) {
    track_live(static_cast<RenderTarget*>(this));
    create_attachments({GlCubeTexture::target(color.face), color.cube ? color.cube->id() : 0, color.level}, depth);
}

void GlRenderTarget::create_attachments(const ColorAttachment& color, const GlTexture* depth) {
    const GlApi& gl = gl_state()->api();
    gl.glGenFramebuffers(1, &fbo_);
    const GLuint prev_draw = gl_state()->draw_fbo();
    const GLuint prev_read = gl_state()->read_fbo();
    gl_state()->bind_both_fbo(fbo_);
    if (color.texture)
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, color.target, color.texture,
                                  GLint(color.level));
    const GLuint draw = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &draw);
    if (depth) {
        const bool stencil = depth->format() == Format::Depth24Stencil8;
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                                  depth->target(), depth->id(), 0);
    }
    const GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    complete_ = status == GL_FRAMEBUFFER_COMPLETE;
    if (!complete_) log_line("GL: framebuffer incomplete (0x%x)", status);
    gl_state()->bind_draw_fbo(prev_draw);
    gl_state()->bind_read_fbo(prev_read);
    gl_state()->check("RenderTarget");
}

GlRenderTarget::~GlRenderTarget() {
    if (fbo_) {
        gl_state()->forget_fbo(fbo_);
        gl_state()->api().glDeleteFramebuffers(1, &fbo_);
    }
}

// ---- GlQuery ----

GlQuery::GlQuery(std::shared_ptr<GlState> state) : state_(std::move(state)) {
    state_->api().glGenQueries(1, &id_);
}

GlQuery::~GlQuery() {
    if (id_) state_->api().glDeleteQueries(1, &id_);
}

void GlQuery::begin() {
    state_->note_call();
    state_->api().glBeginQuery(GL_SAMPLES_PASSED, id_);
    issued_ = false;
}

void GlQuery::end() {
    state_->note_call();
    state_->api().glEndQuery(GL_SAMPLES_PASSED);
    issued_ = true;
}

bool GlQuery::available() const {
    if (!issued_) return false;
    GLuint ready = 0;
    state_->note_call();
    state_->api().glGetQueryObjectuiv(id_, GL_QUERY_RESULT_AVAILABLE, &ready);
    return ready != 0;
}

uint32_t GlQuery::result() {
    if (!issued_) return 0;
    GLuint samples = 0;
    state_->note_call();
    state_->api().glGetQueryObjectuiv(id_, GL_QUERY_RESULT, &samples);
    return samples;
}

}  // namespace nfsu::render::gl
