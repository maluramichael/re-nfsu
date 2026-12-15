#pragma once
// Ressourcen der Direct3D-9-Teilmenge: Texturen, Flächen, Puffer, Deklarationen, Shader. Alle GL-Aufrufe laufen auf dem
// Thread des Geräts (ein Kontext, wie unter Direct3D 9).
#include "gl_internal.h"

namespace nfsu::d3dgl {

struct FormatInfo {
    GLenum internal = 0, format = 0, type = 0;  // unkomprimiert
    bool compressed = false;
    GLenum compressed_internal = 0;
    int block_bytes = 0;        // je 4x4-Block (komprimiert)
    int pixel_bytes = 0;        // je Pixel (unkomprimiert)
    bool opaque_alpha = false;  // X8R8G8B8: Alpha ist immer 1
};
FormatInfo format_info(D3DFORMAT f);
// Bytes einer Zeile (komprimiert: einer Blockzeile) und Zeilenzahl für eine Stufe.
UINT level_pitch(D3DFORMAT f, UINT width);
UINT level_rows(D3DFORMAT f, UINT height);

class SurfaceImpl;

// 2D-Textur (auch Rendertextur). Die Stufen liegen nur auf der GPU; LockRect gibt einen Zwischenspeicher, UnlockRect
// lädt hoch (Lesen mit D3DLOCK_READONLY holt vorher die Stufe zurück).
class TextureImpl final : public Counted<IDirect3DTexture9> {
public:
    TextureImpl(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool);
    ~TextureImpl() override;
    HRESULT GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) override;
    HRESULT GetSurfaceLevel(UINT level, IDirect3DSurface9** surface) override;
    HRESULT LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) override;
    HRESULT UnlockRect(UINT level) override;

    GLuint id() const { return id_; }
    UINT levels() const { return levels_; }
    UINT width(UINT level) const;
    UINT height(UINT level) const;
    D3DFORMAT format() const { return format_; }
    DWORD usage() const { return usage_; }
    D3DPOOL pool() const { return pool_; }

private:
    GLuint id_ = 0;
    UINT width_, height_, levels_;
    DWORD usage_;
    D3DFORMAT format_;
    D3DPOOL pool_;
    std::vector<std::vector<uint8_t>> staging_;  // je Stufe, solange gesperrt
    std::vector<bool> locked_readonly_;
    std::vector<bool> filled_;  // je Stufe schon Speicher (Rendertextur oder UnlockRect)

public:
    // Alle Stufen bis levels-1 haben Inhalt. Sonst ist die Textur für GL unvollständig und liest sich schwarz.
    bool complete() const;
    UINT filled_levels() const;
};

class CubeTextureImpl final : public Counted<IDirect3DCubeTexture9> {
public:
    CubeTextureImpl(UINT edge, UINT levels, DWORD usage, D3DFORMAT format);
    ~CubeTextureImpl() override;
    HRESULT GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** surface) override;
    GLuint id() const { return id_; }
    UINT edge() const { return edge_; }
    D3DFORMAT format() const { return format_; }

private:
    GLuint id_ = 0;
    UINT edge_, levels_;
    D3DFORMAT format_;
};

// Fläche: Stufe einer Textur, Seite einer Cubemap, der Bildpuffer, eine Tiefenfläche oder Systemspeicher.
class SurfaceImpl final : public Counted<IDirect3DSurface9> {
public:
    enum class Kind { TextureLevel, CubeFace, BackBuffer, Depth, SystemMemory };

    static SurfaceImpl* texture_level(TextureImpl* t, UINT level);
    static SurfaceImpl* cube_face(CubeTextureImpl* t, int face, UINT level);
    static SurfaceImpl* back_buffer(UINT width, UINT height);
    static SurfaceImpl* depth(UINT width, UINT height, D3DFORMAT format);
    static SurfaceImpl* system_memory(UINT width, UINT height, D3DFORMAT format);
    ~SurfaceImpl() override;

    HRESULT GetDesc(D3DSURFACE_DESC* desc) override;
    HRESULT LockRect(D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) override;
    HRESULT UnlockRect() override;

    Kind kind() const { return kind_; }
    UINT width() const { return width_; }
    UINT height() const { return height_; }
    D3DFORMAT format() const { return format_; }
    // Für Rendertextur-Flächen: Zielobjekt und Stufe/Seite.
    GLuint texture_id() const;
    GLenum texture_target() const;
    UINT level() const { return level_; }
    GLuint renderbuffer() const { return renderbuffer_; }
    std::vector<uint8_t>& memory() { return memory_; }
    void resize_back_buffer(UINT w, UINT h) {
        width_ = w;
        height_ = h;
    }

private:
    SurfaceImpl() = default;
    Kind kind_ = Kind::SystemMemory;
    Ref<IUnknown> parent_;
    TextureImpl* texture_ = nullptr;
    CubeTextureImpl* cube_ = nullptr;
    int face_ = 0;
    UINT level_ = 0;
    UINT width_ = 0, height_ = 0;
    D3DFORMAT format_ = D3DFMT_UNKNOWN;
    GLuint renderbuffer_ = 0;
    std::vector<uint8_t> memory_;  // Systemspeicher
};

class BufferBase {
public:
    BufferBase(GLenum target, UINT length);
    ~BufferBase();
    GLuint id() const { return id_; }
    HRESULT lock(UINT offset, UINT size, void** data);
    HRESULT unlock();
    UINT length() const { return length_; }

private:
    GLuint id_ = 0;
    UINT length_;
    UINT lock_offset_ = 0;
    std::vector<uint8_t> staging_;
    bool locked_ = false;
};

class VertexBufferImpl final : public Counted<IDirect3DVertexBuffer9>, public BufferBase {
public:
    explicit VertexBufferImpl(UINT length) : BufferBase(GL_ARRAY_BUFFER, length) {}
    HRESULT Lock(UINT offset, UINT size, void** data, DWORD) override { return lock(offset, size, data); }
    HRESULT Unlock() override { return unlock(); }
};

class IndexBufferImpl final : public Counted<IDirect3DIndexBuffer9>, public BufferBase {
public:
    IndexBufferImpl(UINT length, D3DFORMAT format) : BufferBase(GL_ELEMENT_ARRAY_BUFFER, length), format_(format) {}
    HRESULT Lock(UINT offset, UINT size, void** data, DWORD) override { return lock(offset, size, data); }
    HRESULT Unlock() override { return unlock(); }
    D3DFORMAT format() const { return format_; }

private:
    D3DFORMAT format_;
};

class DeclarationImpl final : public Counted<IDirect3DVertexDeclaration9> {
public:
    explicit DeclarationImpl(std::vector<Element> e) : elements(std::move(e)) {}
    std::vector<Element> elements;
};

// Quelltext des Shaders. Gelinkt wird erst beim Zeichnen, wenn Vertex- und Pixelshader zusammen feststehen.
class ShaderSource {
public:
    explicit ShaderSource(const char* text) : text(text) {}
    std::string text;
};
class VertexShaderImpl final : public Counted<IDirect3DVertexShader9>, public ShaderSource {
public:
    using ShaderSource::ShaderSource;
};
class PixelShaderImpl final : public Counted<IDirect3DPixelShader9>, public ShaderSource {
public:
    using ShaderSource::ShaderSource;
};

class QueryImpl final : public Counted<IDirect3DQuery9> {
public:
    QueryImpl();
    ~QueryImpl() override;
    HRESULT Issue(DWORD flags) override;
    HRESULT GetData(void* data, DWORD size, DWORD flags) override;

private:
    GLuint id_ = 0;
    bool issued_ = false;
};

// Erzeuger für Vertex- und Pixelshader mit dem Vorspann (gl_shaders.cpp).
std::string vertex_prelude();
std::string fragment_prelude();
extern const char* const kFixedVertexShader;
extern const char* const kFixedFragmentShader;

}  // namespace nfsu::d3dgl
