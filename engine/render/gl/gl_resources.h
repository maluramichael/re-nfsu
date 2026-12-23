#pragma once
// GL resource implementations of the backend-neutral renderer interfaces for OpenGL 4.1 Core.
// DXT/S3TC format handling is isolated in gl_format.cpp.
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/device.h"
#include "render/gl/gl_state.h"

namespace nfsu::render::gl {

struct GlFormatInfo {
    GLenum internal = 0;
    GLenum format = 0;
    GLenum type = 0;
    GLenum compressed_internal = 0;
    bool compressed = false;
    bool depth = false;
    bool opaque_alpha = false;
    bool bgra = false;
    int block_bytes = 0;
    int pixel_bytes = 0;
};

GlFormatInfo format_info(Format format);
uint32_t mip_dim(uint32_t base, uint32_t level);
uint32_t level_pitch(Format format, uint32_t width);
uint32_t level_rows(Format format, uint32_t height);
uint32_t full_chain(uint32_t width, uint32_t height);

class GlTexture final : public Texture, private GlLiveResource {
public:
    GlTexture(const TextureDesc& desc, std::shared_ptr<GlState> state);
    ~GlTexture() override;
    GlTexture(const GlTexture&) = delete;
    GlTexture& operator=(const GlTexture&) = delete;

    uint32_t width(uint32_t level = 0) const override;
    uint32_t height(uint32_t level = 0) const override;
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return format_; }
    bool render_target() const override { return render_target_; }
    TextureData lock(uint32_t level = 0, bool read_only = false) override;
    void unlock(uint32_t level = 0) override;

    GLuint id() const { return id_; }

private:
    void allocate_level(uint32_t level, const void* data);
    void update_level(uint32_t level, const void* data);
    void read_level(uint32_t level, void* data);

    GLuint id_ = 0;
    uint32_t width_ = 0, height_ = 0, levels_ = 0;
    Format format_ = Format::Unknown;
    bool render_target_ = false;
    std::vector<std::vector<uint8_t>> staging_;
    std::vector<bool> locked_;
    std::vector<bool> readonly_;
    std::vector<bool> filled_;
};

class GlCubeTexture final : public CubeTexture, private GlLiveResource {
public:
    GlCubeTexture(const CubeTextureDesc& desc, std::shared_ptr<GlState> state);
    ~GlCubeTexture() override;
    GlCubeTexture(const GlCubeTexture&) = delete;
    GlCubeTexture& operator=(const GlCubeTexture&) = delete;

    uint32_t edge() const override { return edge_; }
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return format_; }
    bool render_target() const override { return render_target_; }
    TextureData lock(CubeFace face, uint32_t level = 0, bool read_only = false) override;
    void unlock(CubeFace face, uint32_t level = 0) override;

    GLuint id() const { return id_; }
    GLenum target(CubeFace face) const { return GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face); }

private:
    GLuint id_ = 0;
    uint32_t edge_ = 0, levels_ = 0;
    Format format_ = Format::Unknown;
    bool render_target_ = false;
    std::vector<std::vector<uint8_t>> staging_;  // [face * levels + level]
    std::vector<bool> locked_;
    std::vector<bool> readonly_;
};

struct UniformUploadCache {
    GLuint buffer = 0;
    uint32_t offset = 0;
    uint32_t version = 0;
    uint32_t ring_index = 0;
    uint64_t ring_generation = 0;
    uint64_t ring_serial = 0;
};

class GlBuffer final : public Buffer, private GlLiveResource {
public:
    GlBuffer(const BufferDesc& desc, std::shared_ptr<GlState> state);
    ~GlBuffer() override;
    GlBuffer(const GlBuffer&) = delete;
    GlBuffer& operator=(const GlBuffer&) = delete;

    uint32_t size() const override { return size_; }
    BufferKind kind() const override { return kind_; }
    void update(uint32_t offset, const void* data, uint32_t bytes) override;
    void* lock(uint32_t offset, uint32_t bytes, bool write_only = true) override;
    void unlock() override;

    GLuint id() const { return id_; }
    bool index32() const { return index32_; }
    const uint8_t* uniform_data() const { return uniform_shadow_.data(); }
    uint32_t uniform_version() const { return uniform_version_; }
    UniformUploadCache& uniform_upload_cache() { return uniform_cache_; }

private:
    GLuint id_ = 0;
    uint32_t size_ = 0;
    BufferKind kind_ = BufferKind::Vertex;
    BufferUsage usage_ = BufferUsage::Static;
    bool index32_ = false;
    std::vector<uint8_t> uniform_shadow_;
    uint32_t uniform_version_ = 0;
    UniformUploadCache uniform_cache_;
    std::vector<uint8_t> staging_;
    uint32_t lock_offset_ = 0;
    uint32_t lock_size_ = 0;
    bool locked_ = false;
};

class GlShader final : public Shader {
public:
    GlShader(ShaderStage stage, const char* source, const std::shared_ptr<GlState>& state);
    ~GlShader() override;
    GlShader(const GlShader&) = delete;
    GlShader& operator=(const GlShader&) = delete;

    ShaderStage stage() const override { return stage_; }
    GLuint id() const { return id_; }

private:
    std::shared_ptr<GlState> state_;
    GLuint id_ = 0;
    ShaderStage stage_ = ShaderStage::Vertex;
};

class GlProgram final : public Program {
public:
    GlProgram(const ProgramDesc& desc, const std::shared_ptr<GlState>& state);
    ~GlProgram() override;
    GlProgram(const GlProgram&) = delete;
    GlProgram& operator=(const GlProgram&) = delete;

    GLuint id() const { return id_; }
    void sync_builtin(const float viewport[4], const float inv_viewport[2], int alpha_enabled, int alpha_func,
                      int alpha_ref, uint64_t generation);

private:
    std::shared_ptr<GlState> state_;
    GLuint id_ = 0;
    GLint builtin_viewport_ = -1;
    GLint builtin_inv_viewport_ = -1;
    GLint builtin_alpha_enabled_ = -1;
    GLint builtin_alpha_func_ = -1;
    GLint builtin_alpha_ref_ = -1;
    bool builtin_valid_ = false;
    uint64_t builtin_sync_generation_ = 0;
    float builtin_viewport_cache_[4] = {};
    float builtin_inv_cache_[2] = {};
    int builtin_alpha_enabled_cache_ = 0;
    int builtin_alpha_func_cache_ = 0;
    int builtin_alpha_ref_cache_ = 0;
};

class GlPipeline final : public Pipeline, private GlLiveResource {
public:
    GlPipeline(const PipelineDesc& desc, GlProgram* program, const std::shared_ptr<GlState>& state);
    ~GlPipeline() override = default;
    GlPipeline(const GlPipeline&) = delete;
    GlPipeline& operator=(const GlPipeline&) = delete;

    GlProgram* program() const { return program_; }
    const PipelineDesc& desc() const { return desc_; }
    const VertexLayout* layout() const { return desc_.layout; }
    uint64_t layout_hash() const { return layout_hash_; }

private:
    GlProgram* program_ = nullptr;
    PipelineDesc desc_;
    uint64_t layout_hash_ = 0;
};

class GlRenderTarget final : public RenderTarget, private GlLiveResource {
public:
    GlRenderTarget(GlTexture* color, uint32_t level, GlTexture* depth, std::shared_ptr<GlState> state);
    GlRenderTarget(GlCubeTexture* cube, CubeFace face, uint32_t level, GlTexture* depth,
                   std::shared_ptr<GlState> state);
    ~GlRenderTarget() override;
    GlRenderTarget(const GlRenderTarget&) = delete;
    GlRenderTarget& operator=(const GlRenderTarget&) = delete;

    int width() const override { return width_; }
    int height() const override { return height_; }
    Texture* color_texture() const override { return color_; }
    GLuint fbo() const { return fbo_; }

private:
    void create_attachments(GlTexture* color, GlCubeTexture* cube, CubeFace face, uint32_t level, GlTexture* depth);

    GLuint fbo_ = 0;
    int width_ = 0, height_ = 0;
    GlTexture* color_ = nullptr;
};

class GlQuery final : public Query {
public:
    explicit GlQuery(std::shared_ptr<GlState> state);
    ~GlQuery() override;
    GlQuery(const GlQuery&) = delete;
    GlQuery& operator=(const GlQuery&) = delete;

    void begin() override;
    void end() override;
    bool available() const override;
    uint32_t result() override;

private:
    std::shared_ptr<GlState> state_;
    GLuint id_ = 0;
    bool issued_ = false;
};

}  // namespace nfsu::render::gl
