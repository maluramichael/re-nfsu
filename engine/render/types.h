#pragma once
// Value types of the renderer that every backend shares (Direct3D 9 with shader model 2, OpenGL 4.1 Core).
#include <cstdint>
#include <vector>

namespace nfsu::render {

enum class Format : uint8_t {
    Unknown = 0,
    BGRA8,
    BGRX8,  // BGRA bytes, alpha is forced to 1 when sampled
    DXT1,
    DXT3,
    DXT5,
    Depth24Stencil8,
    Depth16,
    RGBA16F,  // render targets only: keeps what is brighter than white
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
    Format format = Format::BGRA8;
    bool render_target = false;
    bool dynamic = false;
    // More than one: only for render targets with one level. Shaders cannot read it, Device::copy_scaled averages the
    // samples into a plain target of the same size. At most Device::max_samples.
    uint32_t samples = 1;
};

inline TextureDesc target_desc(int width, int height, Format format, uint32_t samples = 1) {
    TextureDesc desc;
    desc.width = static_cast<uint32_t>(width);
    desc.height = static_cast<uint32_t>(height);
    desc.format = format;
    desc.render_target = true;
    desc.samples = samples;
    return desc;
}

struct CubeTextureDesc {
    uint32_t edge = 1;
    uint32_t mip_levels = 1;  // 0: full chain
    Format format = Format::BGRA8;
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

// One shader in the language of every backend that has it, embedded by engine/CMakeLists.txt.
struct ShaderCode {
    const char* glsl = nullptr;     // shaders/gl/<name>.glsl
    const uint8_t* d3d9 = nullptr;  // shaders/<name>.hlsl, compiled. Null for a vertex shader: the vertices are already
                                    // in screen coordinates (x, y in pixels, z, 1/w) and Direct3D 9 needs none.
};

struct AttributeBinding {
    const char* name = nullptr;
    uint32_t location = 0;
};

// Where a part of a uniform block goes on hardware without uniform buffers: registers of four floats of one stage.
struct ConstantRange {
    uint32_t offset = 0;  // bytes from the start of the block
    uint32_t first_register = 0;
    uint32_t count = 0;            // registers
    uint32_t instance_stride = 0;  // bytes to the same part of the next instance, 0: all instances share it
    ShaderStage stage = ShaderStage::Vertex;
};

struct UniformBlockBinding {
    const char* name = nullptr;
    uint32_t binding = 0;
    // Empty: the whole block from vertex register 0. The "= {}" keeps clang's -Wmissing-field-initializers quiet.
    std::vector<ConstantRange> constants = {};  // NOLINT(readability-redundant-member-init)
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

// A mode of the screen for exclusive full screen.
struct DisplayMode {
    int width = 0;
    int height = 0;
    uint32_t refresh_rate = 0;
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
