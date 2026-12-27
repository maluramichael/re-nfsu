#include "render/gl/gl_resources.h"

#include <algorithm>

namespace nfsu::render::gl {

GlFormatInfo format_info(Format format) {
    GlFormatInfo i;
    switch (format) {
        case Format::BGRA8:
        case Format::BGRX8:
            i.internal = GL_RGBA8;
            i.format = GL_BGRA;
            i.type = GL_UNSIGNED_INT_8_8_8_8_REV;
            i.pixel_bytes = 4;
            i.bgra = true;
            i.opaque_alpha = format == Format::BGRX8;
            break;
        case Format::DXT1:
            i.compressed = true;
            i.compressed_internal = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
            i.block_bytes = 8;
            break;
        case Format::DXT3:
            i.compressed = true;
            i.compressed_internal = GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
            i.block_bytes = 16;
            break;
        case Format::DXT5:
            i.compressed = true;
            i.compressed_internal = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
            i.block_bytes = 16;
            break;
        case Format::Depth24Stencil8:
            i.internal = GL_DEPTH24_STENCIL8;
            i.format = GL_DEPTH_STENCIL;
            i.type = GL_UNSIGNED_INT_24_8;
            i.depth = true;
            i.pixel_bytes = 4;
            break;
        case Format::Depth16:
            i.internal = GL_DEPTH_COMPONENT16;
            i.format = GL_DEPTH_COMPONENT;
            i.type = GL_UNSIGNED_SHORT;
            i.depth = true;
            i.pixel_bytes = 2;
            break;
        case Format::RGBA16F:
            i.internal = GL_RGBA16F;
            i.format = GL_RGBA;
            i.type = GL_HALF_FLOAT;
            i.pixel_bytes = 8;
            break;
        case Format::Unknown:
        default:
            i.internal = GL_RGBA8;
            i.format = GL_RGBA;
            i.type = GL_UNSIGNED_BYTE;
            i.pixel_bytes = 4;
            break;
    }
    return i;
}

uint32_t mip_dim(uint32_t base, uint32_t level) {
    const uint32_t d = base >> level;
    return std::max(1u, d);
}

uint32_t level_pitch(Format format, uint32_t width) {
    const GlFormatInfo i = format_info(format);
    if (i.compressed) return ((width + 3) / 4) * static_cast<uint32_t>(i.block_bytes);
    return width * static_cast<uint32_t>(i.pixel_bytes);
}

uint32_t level_rows(Format format, uint32_t height) {
    return format_info(format).compressed ? (height + 3) / 4 : height;
}

uint32_t full_chain(uint32_t width, uint32_t height) {
    uint32_t n = 1;
    while (width > 1 || height > 1) {
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
        ++n;
    }
    return n;
}

}  // namespace nfsu::render::gl
