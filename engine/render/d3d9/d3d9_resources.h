#pragma once
// Resources of the Direct3D 9 backend (shader model 2, Windows XP). Textures and buffers live in D3DPOOL_MANAGED and
// survive a reset of the device. Render targets, depth surfaces and queries cannot: they register with the context,
// which releases them before IDirect3DDevice9::Reset and creates them again afterwards (black).
#include <d3d9.h>

#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

#include "render/d3d9/com_ptr.h"
#include "render/device.h"

namespace nfsu::render::d3d9 {

// What a reset of the device takes away.
class VolatileResource {
public:
    VolatileResource() = default;
    virtual ~VolatileResource() = default;
    VolatileResource(const VolatileResource&) = delete;
    VolatileResource& operator=(const VolatileResource&) = delete;
    VolatileResource(VolatileResource&&) = delete;
    VolatileResource& operator=(VolatileResource&&) = delete;
    virtual void release() = 0;
    virtual bool create() = 0;
};

class ResourceObserver {
public:
    ResourceObserver() = default;
    ResourceObserver(const ResourceObserver&) = delete;
    ResourceObserver& operator=(const ResourceObserver&) = delete;
    ResourceObserver(ResourceObserver&&) = delete;
    ResourceObserver& operator=(ResourceObserver&&) = delete;
    virtual void resource_destroyed(const void* resource) = 0;

protected:
    ~ResourceObserver() = default;
};

// Shared by the device and everything it created: a resource may outlive the device object.
struct Context {
    ComPtr<IDirect3DDevice9> device;
    std::unordered_set<const void*> alive;  // by the address of the neutral interface, for state snapshots
    std::unordered_set<VolatileResource*> volatiles;
    ResourceObserver* observer = nullptr;
};
using ContextPtr = std::shared_ptr<Context>;

// Keeps the entry of one resource in Context::alive. Last member of a resource, so the observer hears of the end first.
class LiveEntry {
public:
    LiveEntry(ContextPtr context, const void* resource) : context_(std::move(context)), resource_(resource) {
        context_->alive.insert(resource_);
    }
    ~LiveEntry() {
        context_->alive.erase(resource_);
        if (context_->observer) context_->observer->resource_destroyed(resource_);
    }
    LiveEntry(const LiveEntry&) = delete;
    LiveEntry& operator=(const LiveEntry&) = delete;
    LiveEntry(LiveEntry&&) = delete;
    LiveEntry& operator=(LiveEntry&&) = delete;

private:
    ContextPtr context_;
    const void* resource_;
};

class D3d9Texture final : public Texture, private VolatileResource {
public:
    D3d9Texture(const TextureDesc& desc, ContextPtr context);
    ~D3d9Texture() override;
    D3d9Texture(const D3d9Texture&) = delete;
    D3d9Texture& operator=(const D3d9Texture&) = delete;
    D3d9Texture(D3d9Texture&&) = delete;
    D3d9Texture& operator=(D3d9Texture&&) = delete;

    bool valid() const { return texture_ || surface_; }
    uint32_t width(uint32_t level = 0) const override;
    uint32_t height(uint32_t level = 0) const override;
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return desc_.format; }
    bool render_target() const override { return desc_.render_target; }
    TextureData lock(uint32_t level = 0, LockMode mode = LockMode::Write) override;
    void unlock(uint32_t level = 0) override;

    IDirect3DTexture9* texture() const { return texture_.get(); }
    // The depth or multisampled surface, or one level of a colour render target.
    ComPtr<IDirect3DSurface9> surface(uint32_t level) const;

private:
    void release() override;
    bool create() override;

    ContextPtr context_;
    TextureDesc desc_;
    uint32_t levels_ = 0;
    ComPtr<IDirect3DTexture9> texture_;
    ComPtr<IDirect3DSurface9> surface_;    // depth formats and multisampled targets
    ComPtr<IDirect3DSurface9> read_back_;  // while a render target is locked for reading
    LiveEntry live_;
};

class D3d9CubeTexture final : public CubeTexture, private VolatileResource {
public:
    D3d9CubeTexture(const CubeTextureDesc& desc, ContextPtr context);
    ~D3d9CubeTexture() override;
    D3d9CubeTexture(const D3d9CubeTexture&) = delete;
    D3d9CubeTexture& operator=(const D3d9CubeTexture&) = delete;
    D3d9CubeTexture(D3d9CubeTexture&&) = delete;
    D3d9CubeTexture& operator=(D3d9CubeTexture&&) = delete;

    bool valid() const { return static_cast<bool>(texture_); }
    uint32_t edge() const override { return desc_.edge; }
    uint32_t mip_levels() const override { return levels_; }
    Format format() const override { return desc_.format; }
    bool render_target() const override { return desc_.render_target; }
    TextureData lock(CubeFace face, uint32_t level = 0, LockMode mode = LockMode::Write) override;
    void unlock(CubeFace face, uint32_t level = 0) override;
    void build_levels() override;

    IDirect3DCubeTexture9* texture() const { return texture_.get(); }
    ComPtr<IDirect3DSurface9> surface(CubeFace face, uint32_t level) const;

private:
    void release() override;
    bool create() override;

    ContextPtr context_;
    CubeTextureDesc desc_;
    uint32_t levels_ = 0;
    ComPtr<IDirect3DCubeTexture9> texture_;
    ComPtr<IDirect3DSurface9> read_back_;
    LiveEntry live_;
};

class D3d9Buffer final : public Buffer {
public:
    D3d9Buffer(const BufferDesc& desc, ContextPtr context);

    bool valid() const { return vertices_ || indices_ || desc_.kind == BufferKind::Uniform; }
    uint32_t size() const override { return desc_.size; }
    BufferKind kind() const override { return desc_.kind; }
    void update(uint32_t offset, const void* data, uint32_t bytes) override;
    void* lock(uint32_t offset, uint32_t bytes, bool write_only = true) override;
    void unlock() override;

    IDirect3DVertexBuffer9* vertices() const { return vertices_.get(); }
    IDirect3DIndexBuffer9* indices() const { return indices_.get(); }
    // Uniform buffers stay in memory, padded to whole registers: the device sets the constants when it draws.
    const std::vector<uint8_t>& uniforms() const { return uniforms_; }

private:
    ContextPtr context_;
    BufferDesc desc_;
    ComPtr<IDirect3DVertexBuffer9> vertices_;
    ComPtr<IDirect3DIndexBuffer9> indices_;
    std::vector<uint8_t> uniforms_;
    LiveEntry live_;
};

class D3d9Shader final : public Shader {
public:
    D3d9Shader(ShaderStage stage, const ShaderCode& code, const Context& context);
    ShaderStage stage() const override { return stage_; }
    // Null for vertices that are already in screen coordinates.
    const ComPtr<IDirect3DVertexShader9>& vertex() const { return vertex_; }
    const ComPtr<IDirect3DPixelShader9>& pixel() const { return pixel_; }

private:
    ShaderStage stage_;
    ComPtr<IDirect3DVertexShader9> vertex_;
    ComPtr<IDirect3DPixelShader9> pixel_;
};

// What a pair of shaders needs to draw. Counted references, so a pipeline keeps a copy.
struct ShaderPair {
    struct Block {
        uint32_t binding = 0;
        std::vector<ConstantRange> ranges;
    };
    ComPtr<IDirect3DVertexShader9> vertex;
    ComPtr<IDirect3DPixelShader9> pixel;
    std::vector<Block> blocks;
};

class D3d9Program final : public Program {
public:
    explicit D3d9Program(const ProgramDesc& desc);
    const ShaderPair& shaders() const { return shaders_; }

private:
    ShaderPair shaders_;
};

class D3d9Pipeline final : public Pipeline {
public:
    D3d9Pipeline(const PipelineDesc& desc, ShaderPair shaders, const ContextPtr& context);

    const PipelineDesc& desc() const { return desc_; }
    const ShaderPair& shaders() const { return shaders_; }
    IDirect3DVertexDeclaration9* declaration() const { return declaration_.get(); }
    const std::vector<VertexLayout::Stream>& streams() const { return streams_; }

private:
    PipelineDesc desc_;
    ShaderPair shaders_;
    ComPtr<IDirect3DVertexDeclaration9> declaration_;
    std::vector<VertexLayout::Stream> streams_;
    LiveEntry live_;
};

class D3d9RenderTarget final : public RenderTarget {
public:
    D3d9RenderTarget(D3d9Texture* color, uint32_t level, D3d9Texture* depth, ContextPtr context);
    D3d9RenderTarget(D3d9CubeTexture* cube, CubeFace face, uint32_t level, D3d9Texture* depth, ContextPtr context);
    // The back buffer: the device sets its surfaces with set_surfaces.
    explicit D3d9RenderTarget(ContextPtr context);

    int width() const override { return width_; }
    int height() const override { return height_; }
    Texture* color_texture() const override { return color_; }

    void set_surfaces(ComPtr<IDirect3DSurface9> color, ComPtr<IDirect3DSurface9> depth);
    ComPtr<IDirect3DSurface9> color_surface() const;
    ComPtr<IDirect3DSurface9> depth_surface() const;
    // The texture this target draws into. It must not be read at the same time.
    const IDirect3DBaseTexture9* base_texture() const;

private:
    D3d9Texture* color_ = nullptr;
    D3d9CubeTexture* cube_ = nullptr;
    CubeFace face_ = CubeFace::PositiveX;
    uint32_t level_ = 0;
    D3d9Texture* depth_ = nullptr;
    ComPtr<IDirect3DSurface9> back_color_, back_depth_;
    int width_ = 0, height_ = 0;
    LiveEntry live_;
};

class D3d9Query final : public Query, private VolatileResource {
public:
    explicit D3d9Query(ContextPtr context);
    ~D3d9Query() override;
    D3d9Query(const D3d9Query&) = delete;
    D3d9Query& operator=(const D3d9Query&) = delete;
    D3d9Query(D3d9Query&&) = delete;
    D3d9Query& operator=(D3d9Query&&) = delete;

    bool valid() const { return static_cast<bool>(query_); }
    void begin() override;
    void end() override;
    bool available() const override;
    uint32_t result() override;

private:
    void release() override;
    bool create() override;

    ContextPtr context_;
    ComPtr<IDirect3DQuery9> query_;
    bool issued_ = false;
};

}  // namespace nfsu::render::d3d9
