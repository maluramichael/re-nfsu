#pragma once
// Backend-neutral value types of the native renderer. Everything here is shared by the OpenGL 4.1
// backend; only features of the GL 4.1 Core profile may be used behind it.
#include <cstdint>

namespace nfsu::render {

enum class Format : uint8_t {
    Unknown = 0,
    RGBA8,
    BGRA8,
    BGRX8,  // BGRA bytes, alpha is forced to 1 when sampled
    DXT1,
    DXT3,
    DXT5,
    Depth24Stencil8,
    Depth16,
};

enum class ShaderStage : uint8_t { Vertex, Fragment };

enum class PrimitiveTopology : uint8_t { TriangleList, TriangleStrip, TriangleFan, LineList };

enum class BufferKind : uint8_t { Vertex, Index, Uniform };

enum class BufferUsage : uint8_t { Static, Dynamic };

enum class AttributeType : uint8_t { Float, UByte, UByteBGRA };

enum class BlendFactor : uint8_t {
    Zero,
    One,
    SrcAlpha,
    InvSrcAlpha,
    BlendFactor,
    InvBlendFactor,
};

enum class CompareFunc : uint8_t {
    Never,
    Less,
    Equal,
    LessEqual,
    Greater,
    NotEqual,
    GreaterEqual,
    Always,
};

enum class CullMode : uint8_t { None, Back, Front };

enum class Filter : uint8_t { Point, Linear };

enum class MipFilter : uint8_t { None, Point, Linear };

enum class AddressMode : uint8_t { Wrap, Clamp };

enum class CubeFace : uint8_t {
    PositiveX = 0,
    NegativeX,
    PositiveY,
    NegativeY,
    PositiveZ,
    NegativeZ,
};

// Which planes clear() empties.
enum class ClearPlanes : uint8_t { Color, ColorDepth, All };

// How Texture::lock hands out a level.
enum class LockMode : uint8_t { Write, Read };

struct TextureDesc {
    uint32_t width = 1;
    uint32_t height = 1;
    uint32_t mip_levels = 1;  // 0: full chain down to 1x1
    Format format = Format::RGBA8;
    bool render_target = false;
    bool dynamic = false;
};

struct CubeTextureDesc {
    uint32_t edge = 1;
    uint32_t mip_levels = 1;  // 0: full chain
    Format format = Format::RGBA8;
    bool render_target = false;
};

struct BufferDesc {
    uint32_t size = 0;
    BufferKind kind = BufferKind::Vertex;
    BufferUsage usage = BufferUsage::Static;
    bool index32 = false;
};

struct SamplerDesc {
    AddressMode address_u = AddressMode::Wrap;
    AddressMode address_v = AddressMode::Wrap;
    AddressMode address_w = AddressMode::Wrap;
    Filter min_filter = Filter::Point;
    Filter mag_filter = Filter::Point;
    MipFilter mip_filter = MipFilter::None;

    bool operator==(const SamplerDesc& o) const {
        return address_u == o.address_u && address_v == o.address_v && address_w == o.address_w &&
               min_filter == o.min_filter && mag_filter == o.mag_filter && mip_filter == o.mip_filter;
    }
};

struct AttributeBinding {
    const char* name = nullptr;
    uint32_t location = 0;
};

struct UniformBlockBinding {
    const char* name = nullptr;
    uint32_t binding = 0;
};

struct VertexAttribute {
    uint32_t location = 0;
    uint32_t buffer_slot = 0;
    uint32_t offset = 0;
    uint32_t components = 3;
    AttributeType type = AttributeType::Float;
    bool normalized = false;
    uint32_t divisor = 0;
};

struct BlendState {
    bool enabled = false;
    BlendFactor src = BlendFactor::One;
    BlendFactor dst = BlendFactor::Zero;
};

struct DepthState {
    bool test = false;
    bool write = false;
    CompareFunc func = CompareFunc::Less;
};

struct ColorMask {
    bool r = true;
    bool g = true;
    bool b = true;
    bool a = true;
};

class VertexLayout;

struct PipelineDesc {
    class Program* program = nullptr;
    BlendState blend;
    DepthState depth;
    CullMode cull = CullMode::None;
    ColorMask color_mask;
    bool alpha_test = false;
    CompareFunc alpha_func = CompareFunc::Always;
    float alpha_ref = 0.0f;  // 0..1
    VertexLayout* layout = nullptr;
};

struct Viewport {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

// Clear color as 0xAARRGGBB, matching the game's existing color values.
inline float argb_red(uint32_t c) {
    return float((c >> 16) & 0xff) / 255.0f;
}
inline float argb_green(uint32_t c) {
    return float((c >> 8) & 0xff) / 255.0f;
}
inline float argb_blue(uint32_t c) {
    return float(c & 0xff) / 255.0f;
}
inline float argb_alpha(uint32_t c) {
    return float((c >> 24) & 0xff) / 255.0f;
}

}  // namespace nfsu::render
