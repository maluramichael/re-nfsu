#include "render/d3d9/d3d9_resources.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

namespace nfsu::render::d3d9 {
namespace {

D3DFORMAT d3d_format(Format format) {
    switch (format) {
        case Format::BGRA8:
            return D3DFMT_A8R8G8B8;
        case Format::BGRX8:
            return D3DFMT_X8R8G8B8;
        case Format::DXT1:
            return D3DFMT_DXT1;
        case Format::DXT3:
            return D3DFMT_DXT3;
        case Format::DXT5:
            return D3DFMT_DXT5;
        case Format::Depth24Stencil8:
            return D3DFMT_D24S8;
        case Format::Depth16:
            return D3DFMT_D16;
        case Format::RGBA16F:
            return D3DFMT_A16B16G16R16F;
        case Format::Unknown:
            break;
    }
    return D3DFMT_UNKNOWN;
}

bool is_depth(Format format) {
    return format == Format::Depth24Stencil8 || format == Format::Depth16;
}

// A render target cannot be locked: its pixels go through a copy in system memory.
bool copy_to_memory(IDirect3DDevice9* device, IDirect3DSurface9* from, ComPtr<IDirect3DSurface9>& to) {
    D3DSURFACE_DESC desc;
    return from && SUCCEEDED(from->GetDesc(&desc)) &&
           SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM,
                                                         to.put(), nullptr)) &&
           SUCCEEDED(device->GetRenderTargetData(from, to.get()));
}

TextureData locked(HRESULT hr, const D3DLOCKED_RECT& rect) {
    return SUCCEEDED(hr) ? TextureData{rect.pBits, rect.Pitch} : TextureData{};
}

// Attribute locations of the shaders (shaders/gl/*.glsl, a_<name>) and the inputs of the same name in shaders/*.hlsl.
struct Semantic {
    BYTE usage;
    BYTE index;
};
Semantic semantic_of(uint32_t location, bool transformed) {
    switch (location) {
        case 0:
            return {BYTE(transformed ? D3DDECLUSAGE_POSITIONT : D3DDECLUSAGE_POSITION), 0};
        case 1:
            return {D3DDECLUSAGE_BLENDWEIGHT, 0};
        case 2:
            return {D3DDECLUSAGE_BLENDINDICES, 0};
        case 3:
            return {D3DDECLUSAGE_NORMAL, 0};
        case 4:
        case 5:
            return {D3DDECLUSAGE_COLOR, BYTE(location - 4)};
        default:
            return {D3DDECLUSAGE_TEXCOORD, BYTE(location - 6)};
    }
}

BYTE declaration_type(const VertexAttribute& a) {
    if (a.type == AttributeType::UByteBGRA) return D3DDECLTYPE_D3DCOLOR;
    if (a.type == AttributeType::UByte) return D3DDECLTYPE_UBYTE4N;
    return BYTE(D3DDECLTYPE_FLOAT1 + a.components - 1);
}

ComPtr<IDirect3DVertexDeclaration9> make_declaration(IDirect3DDevice9* device, const VertexLayout& layout,
                                                     bool transformed) {
    std::vector<D3DVERTEXELEMENT9> elements;
    for (uint32_t i = 0; i < layout.attribute_count(); ++i) {
        const VertexAttribute& a = layout.attributes()[i];
        const Semantic s = semantic_of(a.location, transformed);
        elements.push_back(
            {WORD(a.buffer_slot), WORD(a.offset), declaration_type(a), D3DDECLMETHOD_DEFAULT, s.usage, s.index});
    }
    elements.push_back(D3DDECL_END());
    ComPtr<IDirect3DVertexDeclaration9> declaration;
    if (FAILED(device->CreateVertexDeclaration(elements.data(), declaration.put())))
        throw std::runtime_error("Direct3D 9: vertex declaration refused");
    return declaration;
}

}  // namespace

// ---- textures ----

D3d9Texture::D3d9Texture(const TextureDesc& desc, ContextPtr context)
    : context_(std::move(context)), desc_(desc), live_(context_, static_cast<Texture*>(this)) {
    create();
    levels_ = texture_ ? texture_->GetLevelCount() : 1;
    if (desc_.render_target) context_->volatiles.insert(this);
}

D3d9Texture::~D3d9Texture() {
    context_->volatiles.erase(this);
}

bool D3d9Texture::create() {
    IDirect3DDevice9* d = context_->device.get();
    const auto samples = desc_.samples > 1 ? D3DMULTISAMPLE_TYPE(desc_.samples) : D3DMULTISAMPLE_NONE;
    if (is_depth(desc_.format)) {
        // Cards without D24S8 (the device then has D16 too, see D3d9Device).
        for (const D3DFORMAT f : {d3d_format(desc_.format), D3DFMT_D24X8, D3DFMT_D16})
            if (SUCCEEDED(d->CreateDepthStencilSurface(desc_.width, desc_.height, f, samples, 0, TRUE, surface_.put(),
                                                       nullptr)))
                return true;
        return false;
    }
    if (samples != D3DMULTISAMPLE_NONE)
        return SUCCEEDED(d->CreateRenderTarget(desc_.width, desc_.height, d3d_format(desc_.format), samples, 0, FALSE,
                                               surface_.put(), nullptr));
    const DWORD usage = desc_.render_target ? D3DUSAGE_RENDERTARGET : 0;
    const D3DPOOL pool = desc_.render_target ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED;
    if (FAILED(d->CreateTexture(desc_.width, desc_.height, desc_.mip_levels, usage, d3d_format(desc_.format), pool,
                                texture_.put(), nullptr)))
        return false;
    if (desc_.render_target) d->ColorFill(surface(0).get(), nullptr, 0);
    return true;
}

void D3d9Texture::release() {
    read_back_.reset();
    surface_.reset();
    texture_.reset();
}

uint32_t D3d9Texture::width(uint32_t level) const {
    return (std::max)(1u, desc_.width >> level);
}

uint32_t D3d9Texture::height(uint32_t level) const {
    return (std::max)(1u, desc_.height >> level);
}

ComPtr<IDirect3DSurface9> D3d9Texture::surface(uint32_t level) const {
    if (surface_) return surface_;
    ComPtr<IDirect3DSurface9> out;
    if (texture_) texture_->GetSurfaceLevel(level, out.put());
    return out;
}

TextureData D3d9Texture::lock(uint32_t level, LockMode mode) {
    D3DLOCKED_RECT rect = {};
    if (!texture_ || level >= levels_) return {};
    if (desc_.render_target) {
        if (mode != LockMode::Read || !copy_to_memory(context_->device.get(), surface(level).get(), read_back_))
            return {};
        return locked(read_back_->LockRect(&rect, nullptr, D3DLOCK_READONLY), rect);
    }
    return locked(texture_->LockRect(level, &rect, nullptr, mode == LockMode::Read ? D3DLOCK_READONLY : 0), rect);
}

void D3d9Texture::unlock(uint32_t level) {
    if (read_back_) {
        read_back_->UnlockRect();
        read_back_.reset();
    } else if (texture_ && !desc_.render_target) {
        texture_->UnlockRect(level);
    }
}

D3d9CubeTexture::D3d9CubeTexture(const CubeTextureDesc& desc, ContextPtr context)
    : context_(std::move(context)), desc_(desc), live_(context_, static_cast<CubeTexture*>(this)) {
    create();
    levels_ = texture_ ? texture_->GetLevelCount() : 1;
    if (desc_.render_target) context_->volatiles.insert(this);
}

D3d9CubeTexture::~D3d9CubeTexture() {
    context_->volatiles.erase(this);
}

bool D3d9CubeTexture::create() {
    IDirect3DDevice9* d = context_->device.get();
    DWORD usage = desc_.render_target ? D3DUSAGE_RENDERTARGET : 0;
    // The driver makes the smaller levels. One that cannot leaves the texture with its largest level.
    if (desc_.render_target && desc_.mip_levels == 0) usage |= D3DUSAGE_AUTOGENMIPMAP;
    if (FAILED(d->CreateCubeTexture(desc_.edge, desc_.mip_levels, usage, d3d_format(desc_.format),
                                    desc_.render_target ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED, texture_.put(), nullptr)))
        return false;
    if (desc_.render_target)
        for (int face = 0; face < 6; ++face) d->ColorFill(surface(CubeFace(face), 0).get(), nullptr, 0);
    return true;
}

void D3d9CubeTexture::build_levels() {
    if (texture_) texture_->GenerateMipSubLevels();
}

void D3d9CubeTexture::release() {
    read_back_.reset();
    texture_.reset();
}

ComPtr<IDirect3DSurface9> D3d9CubeTexture::surface(CubeFace face, uint32_t level) const {
    ComPtr<IDirect3DSurface9> out;
    if (texture_) texture_->GetCubeMapSurface(D3DCUBEMAP_FACES(face), level, out.put());
    return out;
}

TextureData D3d9CubeTexture::lock(CubeFace face, uint32_t level, LockMode mode) {
    D3DLOCKED_RECT rect = {};
    if (!texture_ || level >= levels_) return {};
    if (desc_.render_target) {
        if (mode != LockMode::Read || !copy_to_memory(context_->device.get(), surface(face, level).get(), read_back_))
            return {};
        return locked(read_back_->LockRect(&rect, nullptr, D3DLOCK_READONLY), rect);
    }
    const DWORD flags = mode == LockMode::Read ? D3DLOCK_READONLY : 0;
    return locked(texture_->LockRect(D3DCUBEMAP_FACES(face), level, &rect, nullptr, flags), rect);
}

void D3d9CubeTexture::unlock(CubeFace face, uint32_t level) {
    if (read_back_) {
        read_back_->UnlockRect();
        read_back_.reset();
    } else if (texture_ && !desc_.render_target) {
        texture_->UnlockRect(D3DCUBEMAP_FACES(face), level);
    }
}

// ---- buffers ----

D3d9Buffer::D3d9Buffer(const BufferDesc& desc, ContextPtr context)
    : context_(std::move(context)), desc_(desc), live_(context_, static_cast<Buffer*>(this)) {
    IDirect3DDevice9* d = context_->device.get();
    switch (desc_.kind) {
        case BufferKind::Vertex:
            d->CreateVertexBuffer(desc_.size, D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, vertices_.put(), nullptr);
            break;
        case BufferKind::Index:
            d->CreateIndexBuffer(desc_.size, D3DUSAGE_WRITEONLY, desc_.index32 ? D3DFMT_INDEX32 : D3DFMT_INDEX16,
                                 D3DPOOL_MANAGED, indices_.put(), nullptr);
            break;
        case BufferKind::Uniform:
            uniforms_.resize((size_t(desc_.size) + 15) / 16 * 16);
            break;
    }
}

void D3d9Buffer::update(uint32_t offset, const void* data, uint32_t bytes) {
    void* p = lock(offset, bytes);
    if (!p) return;
    std::memcpy(p, data, bytes);
    unlock();
}

void* D3d9Buffer::lock(uint32_t offset, uint32_t bytes, bool) {
    if (bytes == 0 || offset > desc_.size || bytes > desc_.size - offset) return nullptr;
    if (desc_.kind == BufferKind::Uniform) return uniforms_.data() + offset;
    void* p = nullptr;
    if (vertices_ && FAILED(vertices_->Lock(offset, bytes, &p, 0))) return nullptr;
    if (indices_ && FAILED(indices_->Lock(offset, bytes, &p, 0))) return nullptr;
    return p;
}

void D3d9Buffer::unlock() {
    if (vertices_) vertices_->Unlock();
    if (indices_) indices_->Unlock();
}

// ---- shaders and pipelines ----

D3d9Shader::D3d9Shader(ShaderStage stage, const ShaderCode& code, const Context& context) : stage_(stage) {
    HRESULT hr = D3D_OK;
    const auto* tokens = reinterpret_cast<const DWORD*>(code.d3d9);
    if (stage == ShaderStage::Vertex) {
        // Without a vertex shader the vertices are screen coordinates (POSITIONT), see ShaderCode.
        if (tokens) hr = context.device->CreateVertexShader(tokens, vertex_.put());
    } else {
        hr = tokens ? context.device->CreatePixelShader(tokens, pixel_.put()) : D3DERR_INVALIDCALL;
    }
    if (FAILED(hr)) throw std::runtime_error("Direct3D 9: shader refused, HRESULT " + std::to_string(hr));
}

D3d9Program::D3d9Program(const ProgramDesc& desc) {
    const auto* vs = dynamic_cast<const D3d9Shader*>(desc.vertex);
    const auto* ps = dynamic_cast<const D3d9Shader*>(desc.fragment);
    if (!vs || !ps || vs->stage() != ShaderStage::Vertex || ps->stage() != ShaderStage::Fragment)
        throw std::runtime_error("Direct3D 9: program needs a vertex and a pixel shader");
    shaders_.vertex = vs->vertex();
    shaders_.pixel = ps->pixel();
    for (const UniformBlockBinding& b : desc.uniform_blocks) shaders_.blocks.push_back({b.binding, b.constants});
}

D3d9Pipeline::D3d9Pipeline(const PipelineDesc& desc, ShaderPair shaders, const ContextPtr& context)
    : desc_(desc),
      shaders_(std::move(shaders)),
      declaration_(make_declaration(context->device.get(), *desc.layout, !shaders_.vertex)),
      streams_(desc.layout->streams(), desc.layout->streams() + desc.layout->stream_count()),
      live_(context, static_cast<Pipeline*>(this)) {}

// ---- render targets ----

D3d9RenderTarget::D3d9RenderTarget(D3d9Texture* color, uint32_t level, D3d9Texture* depth, ContextPtr context)
    : color_(color),
      level_(level),
      depth_(depth),
      width_(int(color->width(level))),
      height_(int(color->height(level))),
      live_(std::move(context), static_cast<RenderTarget*>(this)) {}

D3d9RenderTarget::D3d9RenderTarget(D3d9CubeTexture* cube, CubeFace face, uint32_t level, D3d9Texture* depth,
                                   ContextPtr context)
    : cube_(cube),
      face_(face),
      level_(level),
      depth_(depth),
      width_(int((std::max)(1u, cube->edge() >> level))),
      height_(width_),
      live_(std::move(context), static_cast<RenderTarget*>(this)) {}

D3d9RenderTarget::D3d9RenderTarget(ContextPtr context) : live_(std::move(context), static_cast<RenderTarget*>(this)) {}

void D3d9RenderTarget::set_surfaces(ComPtr<IDirect3DSurface9> color, ComPtr<IDirect3DSurface9> depth) {
    back_color_ = std::move(color);
    back_depth_ = std::move(depth);
    D3DSURFACE_DESC desc = {};
    if (back_color_ && SUCCEEDED(back_color_->GetDesc(&desc))) {
        width_ = int(desc.Width);
        height_ = int(desc.Height);
    }
}

ComPtr<IDirect3DSurface9> D3d9RenderTarget::color_surface() const {
    if (color_) return color_->surface(level_);
    if (cube_) return cube_->surface(face_, level_);
    return back_color_;
}

ComPtr<IDirect3DSurface9> D3d9RenderTarget::depth_surface() const {
    return depth_ ? depth_->surface(0) : back_depth_;
}

const IDirect3DBaseTexture9* D3d9RenderTarget::base_texture() const {
    if (color_) return color_->texture();
    return cube_ ? cube_->texture() : nullptr;
}

// ---- queries ----

D3d9Query::D3d9Query(ContextPtr context) : context_(std::move(context)) {
    create();
    context_->volatiles.insert(this);
}

D3d9Query::~D3d9Query() {
    context_->volatiles.erase(this);
}

bool D3d9Query::create() {
    return SUCCEEDED(context_->device->CreateQuery(D3DQUERYTYPE_OCCLUSION, query_.put()));
}

void D3d9Query::release() {
    query_.reset();
    issued_ = false;
}

void D3d9Query::begin() {
    if (query_) query_->Issue(D3DISSUE_BEGIN);
}

void D3d9Query::end() {
    if (query_) issued_ = SUCCEEDED(query_->Issue(D3DISSUE_END));
}

bool D3d9Query::available() const {
    // Everything but S_FALSE is an answer: after a lost device there is nothing to wait for.
    return !issued_ || query_->GetData(nullptr, 0, D3DGETDATA_FLUSH) != S_FALSE;
}

uint32_t D3d9Query::result() {
    if (!issued_) return 0;
    DWORD pixels = 0;
    HRESULT hr = S_FALSE;
    while (hr == S_FALSE) hr = query_->GetData(&pixels, sizeof(pixels), D3DGETDATA_FLUSH);
    return hr == S_OK ? uint32_t(pixels) : 0u;
}

}  // namespace nfsu::render::d3d9
