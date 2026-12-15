#include "gl_resources.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "core/log.h"

namespace nfsu::d3dgl {

bool gl_debug() {
    static const bool on = [] {
        const char* v = std::getenv("NFSU_GL_DEBUG");
        return v && *v && std::strcmp(v, "0") != 0;
    }();
    return on;
}

void gl_check(const char* where) {
    if (!gl_debug()) return;
    for (GLenum e = glGetError(); e != GL_NO_ERROR; e = glGetError()) log_line("GL-Fehler 0x%x bei %s", e, where);
}

// Beim Anlegen einer Textur: Auswahl und Bindung zurücksetzen, damit der Zustand des Geräts nicht verrutscht.
namespace {
struct TextureBindingGuard {
    GLenum target;
    GLint previous = 0;
    explicit TextureBindingGuard(GLenum t) : target(t) {
        glGetIntegerv(t == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_BINDING_CUBE_MAP : GL_TEXTURE_BINDING_2D, &previous);
    }
    ~TextureBindingGuard() { glBindTexture(target, GLuint(previous)); }
};
}  // namespace

FormatInfo format_info(D3DFORMAT f) {
    FormatInfo i;
    switch (f) {
        case D3DFMT_X8R8G8B8:
            i.internal = GL_RGBA8;
            i.format = GL_BGRA;
            i.type = GL_UNSIGNED_INT_8_8_8_8_REV;
            i.pixel_bytes = 4;
            i.opaque_alpha = true;
            break;
        case D3DFMT_DXT1:
            i.compressed = true;
            i.compressed_internal = 0x83F1;  // GL_COMPRESSED_RGBA_S3TC_DXT1_EXT (D3D wertet das 1-Bit-Alpha aus)
            i.block_bytes = 8;
            break;
        case D3DFMT_DXT3:
            i.compressed = true;
            i.compressed_internal = 0x83F2;
            i.block_bytes = 16;
            break;
        case D3DFMT_DXT5:
            i.compressed = true;
            i.compressed_internal = 0x83F3;
            i.block_bytes = 16;
            break;
        case D3DFMT_A8R8G8B8:
        default:
            i.internal = GL_RGBA8;
            i.format = GL_BGRA;
            i.type = GL_UNSIGNED_INT_8_8_8_8_REV;
            i.pixel_bytes = 4;
            break;
    }
    return i;
}

UINT level_pitch(D3DFORMAT f, UINT width) {
    const FormatInfo i = format_info(f);
    if (i.compressed) return ((width + 3) / 4) * UINT(i.block_bytes);
    return width * UINT(i.pixel_bytes);
}

UINT level_rows(D3DFORMAT f, UINT height) {
    return format_info(f).compressed ? (height + 3) / 4 : height;
}

namespace {

UINT mip_dim(UINT base, UINT level) {
    return std::max(1u, base >> level);
}

UINT full_chain(UINT w, UINT h) {
    UINT n = 1;
    while (w > 1 || h > 1) {
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
        ++n;
    }
    return n;
}

// Speicher einer Stufe anlegen (leer), damit spätere Teilladungen und Rendern hinein gehen.
void allocate_level(GLenum target, UINT level, D3DFORMAT f, UINT w, UINT h) {
    const FormatInfo i = format_info(f);
    if (i.compressed) {
        const UINT size = level_pitch(f, w) * level_rows(f, h);
        std::vector<uint8_t> zero(size, 0);
        glCompressedTexImage2D(target, GLint(level), i.compressed_internal, GLsizei(w), GLsizei(h), 0, GLsizei(size),
                               zero.data());
    } else {
        glTexImage2D(target, GLint(level), GLint(i.internal), GLsizei(w), GLsizei(h), 0, i.format, i.type, nullptr);
    }
}

// Ganze Stufe laden (legt den Speicher der Stufe zugleich an: so entfällt das Vorbelegen jeder Stufe).
void upload_level(GLenum target, UINT level, D3DFORMAT f, UINT w, UINT h, const void* data) {
    const FormatInfo i = format_info(f);
    if (i.compressed) {
        const UINT size = level_pitch(f, w) * level_rows(f, h);
        glCompressedTexImage2D(target, GLint(level), i.compressed_internal, GLsizei(w), GLsizei(h), 0, GLsizei(size),
                               data);
    } else {
        glTexImage2D(target, GLint(level), GLint(i.internal), GLsizei(w), GLsizei(h), 0, i.format, i.type, data);
    }
}

}  // namespace

// ---- TextureImpl ----

TextureImpl::TextureImpl(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool)
    : width_(width),
      height_(height),
      levels_(levels == 0 ? full_chain(width, height) : levels),
      usage_(usage),
      format_(format),
      pool_(pool),
      staging_(levels_),
      locked_readonly_(levels_, false),
      filled_(levels_, false) {
    TextureBindingGuard guard(GL_TEXTURE_2D);
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, GLint(levels_ - 1));
    const FormatInfo info = format_info(format);
    if (info.opaque_alpha) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
    // Rendertexturen brauchen ihren Speicher gleich, alle anderen bekommen ihn mit der ersten Ladung (UnlockRect).
    if (usage & D3DUSAGE_RENDERTARGET)
        for (UINT l = 0; l < levels_; ++l) {
            allocate_level(GL_TEXTURE_2D, l, format, mip_dim(width, l), mip_dim(height, l));
            filled_[l] = true;
        }
    gl_check("CreateTexture");
}

TextureImpl::~TextureImpl() {
    if (id_) glDeleteTextures(1, &id_);
}

bool TextureImpl::complete() const {
    return filled_levels() == levels_;
}

UINT TextureImpl::filled_levels() const {
    UINT n = 0;
    for (bool f : filled_) n += f ? 1u : 0u;
    return n;
}

UINT TextureImpl::width(UINT level) const {
    return mip_dim(width_, level);
}
UINT TextureImpl::height(UINT level) const {
    return mip_dim(height_, level);
}

HRESULT TextureImpl::GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) {
    if (level >= levels_) return D3DERR_INVALIDCALL;
    *desc = {format_, D3DRTYPE_SURFACE, usage_, pool_, D3DMULTISAMPLE_NONE, 0, width(level), height(level)};
    return D3D_OK;
}

HRESULT TextureImpl::GetSurfaceLevel(UINT level, IDirect3DSurface9** surface) {
    if (level >= levels_) return D3DERR_INVALIDCALL;
    *surface = SurfaceImpl::texture_level(this, level);
    return D3D_OK;
}

HRESULT TextureImpl::LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) {
    if (level >= levels_ || rect) return D3DERR_INVALIDCALL;  // Teilrechtecke braucht der Spielcode nicht
    const UINT w = width(level), h = height(level);
    const UINT pitch = level_pitch(format_, w);
    staging_[level].assign(size_t(pitch) * level_rows(format_, h), 0);
    locked_readonly_[level] = (flags & D3DLOCK_READONLY) != 0;
    if (locked_readonly_[level] && !format_info(format_).compressed) {
        TextureBindingGuard guard(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, id_);
        const FormatInfo i = format_info(format_);
        glGetTexImage(GL_TEXTURE_2D, GLint(level), i.format, i.type, staging_[level].data());
    }
    locked->Pitch = int(pitch);
    locked->pBits = staging_[level].data();
    return D3D_OK;
}

HRESULT TextureImpl::UnlockRect(UINT level) {
    if (level >= levels_ || staging_[level].empty()) return D3DERR_INVALIDCALL;
    if (!locked_readonly_[level]) {
        TextureBindingGuard guard(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, id_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        upload_level(GL_TEXTURE_2D, level, format_, width(level), height(level), staging_[level].data());
        filled_[level] = true;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl_check("UnlockRect");
    }
    std::vector<uint8_t>().swap(staging_[level]);
    return D3D_OK;
}

// ---- CubeTextureImpl ----

CubeTextureImpl::CubeTextureImpl(UINT edge, UINT levels, DWORD, D3DFORMAT format)
    : edge_(edge), levels_(levels == 0 ? full_chain(edge, edge) : levels), format_(format) {
    TextureBindingGuard guard(GL_TEXTURE_CUBE_MAP);
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, id_);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, GLint(levels_ - 1));
    for (int face = 0; face < 6; ++face)
        for (UINT l = 0; l < levels_; ++l)
            allocate_level(GL_TEXTURE_CUBE_MAP_POSITIVE_X + GLenum(face), l, format, mip_dim(edge, l),
                           mip_dim(edge, l));
    gl_check("CreateCubeTexture");
}

CubeTextureImpl::~CubeTextureImpl() {
    if (id_) glDeleteTextures(1, &id_);
}

HRESULT CubeTextureImpl::GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** surface) {
    if (level >= levels_ || face > D3DCUBEMAP_FACE_NEGATIVE_Z) return D3DERR_INVALIDCALL;
    *surface = SurfaceImpl::cube_face(this, int(face), level);
    return D3D_OK;
}

// ---- SurfaceImpl ----

SurfaceImpl* SurfaceImpl::texture_level(TextureImpl* t, UINT level) {
    auto* s = new SurfaceImpl;
    s->kind_ = Kind::TextureLevel;
    s->parent_ = Ref<IUnknown>(t);
    s->texture_ = t;
    s->level_ = level;
    s->width_ = t->width(level);
    s->height_ = t->height(level);
    s->format_ = t->format();
    return s;
}

SurfaceImpl* SurfaceImpl::cube_face(CubeTextureImpl* t, int face, UINT level) {
    auto* s = new SurfaceImpl;
    s->kind_ = Kind::CubeFace;
    s->parent_ = Ref<IUnknown>(t);
    s->cube_ = t;
    s->face_ = face;
    s->level_ = level;
    s->width_ = s->height_ = mip_dim(t->edge(), level);
    s->format_ = t->format();
    return s;
}

SurfaceImpl* SurfaceImpl::back_buffer(UINT width, UINT height) {
    auto* s = new SurfaceImpl;
    s->kind_ = Kind::BackBuffer;
    s->width_ = width;
    s->height_ = height;
    s->format_ = D3DFMT_X8R8G8B8;
    return s;
}

SurfaceImpl* SurfaceImpl::depth(UINT width, UINT height, D3DFORMAT format) {
    auto* s = new SurfaceImpl;
    s->kind_ = Kind::Depth;
    s->width_ = width;
    s->height_ = height;
    s->format_ = format;
    glGenRenderbuffers(1, &s->renderbuffer_);
    glBindRenderbuffer(GL_RENDERBUFFER, s->renderbuffer_);
    glRenderbufferStorage(GL_RENDERBUFFER, format == D3DFMT_D16 ? GL_DEPTH_COMPONENT16 : GL_DEPTH24_STENCIL8,
                          GLsizei(width), GLsizei(height));
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    return s;
}

SurfaceImpl* SurfaceImpl::system_memory(UINT width, UINT height, D3DFORMAT format) {
    auto* s = new SurfaceImpl;
    s->kind_ = Kind::SystemMemory;
    s->width_ = width;
    s->height_ = height;
    s->format_ = format;
    s->memory_.assign(size_t(level_pitch(format, width)) * level_rows(format, height), 0);
    return s;
}

SurfaceImpl::~SurfaceImpl() {
    if (renderbuffer_) glDeleteRenderbuffers(1, &renderbuffer_);
}

GLuint SurfaceImpl::texture_id() const {
    if (texture_) return texture_->id();
    if (cube_) return cube_->id();
    return 0;
}

GLenum SurfaceImpl::texture_target() const {
    return cube_ ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + GLenum(face_) : GL_TEXTURE_2D;
}

HRESULT SurfaceImpl::GetDesc(D3DSURFACE_DESC* desc) {
    const bool target = kind_ == Kind::BackBuffer || (texture_ && (texture_->usage() & D3DUSAGE_RENDERTARGET)) || cube_;
    *desc = {format_,
             D3DRTYPE_SURFACE,
             target ? D3DUSAGE_RENDERTARGET : 0,
             kind_ == Kind::SystemMemory ? D3DPOOL_SYSTEMMEM : D3DPOOL_DEFAULT,
             D3DMULTISAMPLE_NONE,
             0,
             width_,
             height_};
    return D3D_OK;
}

HRESULT SurfaceImpl::LockRect(D3DLOCKED_RECT* locked, const RECT* rect, DWORD) {
    if (kind_ != Kind::SystemMemory || rect) return D3DERR_INVALIDCALL;
    locked->Pitch = int(level_pitch(format_, width_));
    locked->pBits = memory_.data();
    return D3D_OK;
}

HRESULT SurfaceImpl::UnlockRect() {
    return kind_ == Kind::SystemMemory ? D3D_OK : D3DERR_INVALIDCALL;
}

// ---- Puffer ----

BufferBase::BufferBase(GLenum, UINT length) : length_(length) {
    glGenBuffers(1, &id_);
    // Nicht an das Ziel binden, das beträfe die Vertexanordnung (VAO): GL_COPY_WRITE_BUFFER reicht zum Befüllen.
    glBindBuffer(GL_COPY_WRITE_BUFFER, id_);
    glBufferData(GL_COPY_WRITE_BUFFER, GLsizeiptr(length), nullptr, GL_STATIC_DRAW);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
}

BufferBase::~BufferBase() {
    if (id_) glDeleteBuffers(1, &id_);
}

HRESULT BufferBase::lock(UINT offset, UINT size, void** data) {
    if (locked_) return D3DERR_INVALIDCALL;
    if (size == 0) size = length_ - offset;
    if (offset + size > length_) return D3DERR_INVALIDCALL;
    staging_.assign(size, 0);
    lock_offset_ = offset;
    locked_ = true;
    *data = staging_.data();
    return D3D_OK;
}

HRESULT BufferBase::unlock() {
    if (!locked_) return D3DERR_INVALIDCALL;
    glBindBuffer(GL_COPY_WRITE_BUFFER, id_);
    glBufferSubData(GL_COPY_WRITE_BUFFER, GLintptr(lock_offset_), GLsizeiptr(staging_.size()), staging_.data());
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
    std::vector<uint8_t>().swap(staging_);
    locked_ = false;
    gl_check("Puffer");
    return D3D_OK;
}

// ---- Abfrage ----

QueryImpl::QueryImpl() {
    glGenQueries(1, &id_);
}

QueryImpl::~QueryImpl() {
    if (id_) glDeleteQueries(1, &id_);
}

HRESULT QueryImpl::Issue(DWORD flags) {
    if (flags & D3DISSUE_BEGIN) {
        glBeginQuery(GL_SAMPLES_PASSED, id_);
    } else if (flags & D3DISSUE_END) {
        glEndQuery(GL_SAMPLES_PASSED);
        issued_ = true;
    }
    return D3D_OK;
}

HRESULT QueryImpl::GetData(void* data, DWORD size, DWORD) {
    if (!issued_) return S_FALSE;
    GLuint ready = 0;
    glGetQueryObjectuiv(id_, GL_QUERY_RESULT_AVAILABLE, &ready);
    if (!ready) return S_FALSE;
    GLuint samples = 0;
    glGetQueryObjectuiv(id_, GL_QUERY_RESULT, &samples);
    if (size >= sizeof(DWORD)) *static_cast<DWORD*>(data) = samples;
    return S_OK;
}

}  // namespace nfsu::d3dgl
