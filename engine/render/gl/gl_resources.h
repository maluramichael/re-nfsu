#pragma once
// GL resource implementations of the backend-neutral renderer interfaces for OpenGL 3.3 Core.
// DXT/S3TC format handling is isolated in gl_format.cpp.
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/device.h"
#include "render/gl/gl_live_resource.h"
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
    GlTexture(GlTexture&&) = delete;
    GlTexture& operator=(GlTexture&&) = delete;

    uint32_t width(uint32_t level = 0) const override;
    uint32_t height(uint32_t level = 0) const override;
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return format_; }
    bool render_target() const override { return render_target_; }
    TextureData lock(uint32_t level = 0, LockMode mode = LockMode::Write) override;
    void unlock(uint32_t level = 0) override;

    GLuint id() const { return id_; }
    GLenum target() const { return samples_ > 1 ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D; }

private:
    void allocate_samples();
    void allocate_level(uint32_t level, const void* data);
    void update_level(uint32_t level, const void* data);
    void read_level(uint32_t level, void* data);

    GLuint id_ = 0;
    uint32_t width_ = 0, height_ = 0, levels_ = 0, samples_ = 1;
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
    GlCubeTexture(GlCubeTexture&&) = delete;
    GlCubeTexture& operator=(GlCubeTexture&&) = delete;

    uint32_t edge() const override { return edge_; }
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return format_; }
    bool render_target() const override { return render_target_; }
    TextureData lock(CubeFace face, uint32_t level = 0, LockMode mode = LockMode::Write) override;
    void unlock(CubeFace face, uint32_t level = 0) override;
    void build_levels() override;

    GLuint id() const { return id_; }
    static GLenum target(CubeFace face) { return GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face); }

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
    uint32_t pool_index = 0xFFFFFFFFu;
    uint64_t token = 0;
    uint32_t version = 0;
};

class GlBuffer final : public Buffer, private GlLiveResource {
public:
    GlBuffer(const BufferDesc& desc, std::shared_ptr<GlState> state);
    ~GlBuffer() override;
    GlBuffer(const GlBuffer&) = delete;
    GlBuffer& operator=(const GlBuffer&) = delete;
    GlBuffer(GlBuffer&&) = delete;
    GlBuffer& operator=(GlBuffer&&) = delete;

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
    GlShader(ShaderStage stage, const ShaderCode& code, const std::shared_ptr<GlState>& state);
    ~GlShader() override;
    GlShader(const GlShader&) = delete;
    GlShader& operator=(const GlShader&) = delete;
    GlShader(GlShader&&) = delete;
    GlShader& operator=(GlShader&&) = delete;

    ShaderStage stage() const override { return stage_; }
    GLuint id() const { return id_; }

private:
    std::shared_ptr<GlState> state_;
    GLuint id_ = 0;
    ShaderStage stage_ = ShaderStage::Vertex;
};

// Viewport and alpha test as the shaders see them (render_* uniforms). The device raises the generation with every
// change.
struct BuiltinState {
    float viewport[4] = {};
    float inv_viewport[2] = {};
    int alpha_enabled = 0;
    int alpha_func = 0;
    int alpha_ref = 0;
    uint64_t generation = 1;
};

class GlProgram final : public Program {
public:
    GlProgram(const ProgramDesc& desc, const std::shared_ptr<GlState>& state);
    ~GlProgram() override;
    GlProgram(const GlProgram&) = delete;
    GlProgram& operator=(const GlProgram&) = delete;
    GlProgram(GlProgram&&) = delete;
    GlProgram& operator=(GlProgram&&) = delete;

    GLuint id() const { return id_; }
    void sync_builtin(const BuiltinState& wanted);

private:
    std::shared_ptr<GlState> state_;
    GLuint id_ = 0;
    GLint builtin_viewport_ = -1;
    GLint builtin_inv_viewport_ = -1;
    GLint builtin_alpha_enabled_ = -1;
    GLint builtin_alpha_func_ = -1;
    GLint builtin_alpha_ref_ = -1;
    bool builtin_valid_ = false;  // false until the first sync: builtin_synced_ says nothing yet
    BuiltinState builtin_synced_;
};

class GlPipeline final : public Pipeline, private GlLiveResource {
public:
    GlPipeline(const PipelineDesc& desc, GlProgram* program, const std::shared_ptr<GlState>& state);
    ~GlPipeline() override = default;
    GlPipeline(const GlPipeline&) = delete;
    GlPipeline& operator=(const GlPipeline&) = delete;
    GlPipeline(GlPipeline&&) = delete;
    GlPipeline& operator=(GlPipeline&&) = delete;

    GlProgram* program() const { return program_; }
    const PipelineDesc& desc() const { return desc_; }
    const VertexLayout* layout() const { return desc_.layout; }
    uint64_t layout_hash() const { return layout_hash_; }

private:
    GlProgram* program_ = nullptr;
    PipelineDesc desc_;
    uint64_t layout_hash_ = 0;
};

// One mip level of one side of a cube texture.
struct CubeLevel {
    GlCubeTexture* cube = nullptr;
    CubeFace face = CubeFace::PositiveX;
    uint32_t level = 0;
};

class GlRenderTarget final : public RenderTarget, private GlLiveResource {
public:
    GlRenderTarget(GlTexture* color, uint32_t level, GlTexture* depth, std::shared_ptr<GlState> state);
    GlRenderTarget(const CubeLevel& color, GlTexture* depth, std::shared_ptr<GlState> state);
    ~GlRenderTarget() override;
    GlRenderTarget(const GlRenderTarget&) = delete;
    GlRenderTarget& operator=(const GlRenderTarget&) = delete;
    GlRenderTarget(GlRenderTarget&&) = delete;
    GlRenderTarget& operator=(GlRenderTarget&&) = delete;

    int width() const override { return width_; }
    int height() const override { return height_; }
    Texture* color_texture() const override { return color_; }
    bool complete() const override { return complete_; }
    GLuint fbo() const { return fbo_; }

private:
    struct ColorAttachment {
        GLenum target = GL_TEXTURE_2D;
        GLuint texture = 0;  // 0: no color
        uint32_t level = 0;
    };
    void create_attachments(const ColorAttachment& color, const GlTexture* depth);

    GLuint fbo_ = 0;
    int width_ = 0, height_ = 0;
    GlTexture* color_ = nullptr;
    bool complete_ = false;
};

class GlQuery final : public Query {
public:
    explicit GlQuery(std::shared_ptr<GlState> state);
    ~GlQuery() override;
    GlQuery(const GlQuery&) = delete;
    GlQuery& operator=(const GlQuery&) = delete;
    GlQuery(GlQuery&&) = delete;
    GlQuery& operator=(GlQuery&&) = delete;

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
