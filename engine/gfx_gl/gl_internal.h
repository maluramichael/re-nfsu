#pragma once
// Innenleben der Direct3D-9-Teilmenge auf OpenGL 4.1 Core (macOS). Nur von engine/gfx_gl/*.cpp benutzt.
//
// Festlegungen, die alle Dateien teilen:
//  - Alle Ziele (Bildpuffer und Rendertexturen) liegen so im Speicher wie unter Direct3D: Zeile 0 oben. Dafür wird
//    in jedem Vertexshader y gespiegelt (d3d_clip); Texturkoordinaten, Auslesen und Quadrate gelten damit unverändert.
//  - Tiefe: Direct3D schreibt z in [0, w], OpenGL erwartet [-w, w]: d3d_clip rechnet 2z - w.
//  - Pixelmitte: Direct3D 9 rastert an ganzen Koordinaten, OpenGL an halben: d3d_clip verschiebt um 0,5 Pixel.
//  - Vertexattribute liegen fest nach Bedeutung (attrib_location), Shader-Konstanten als Felder vc[] und pc[].
#define GL_SILENCE_DEPRECATION
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#endif
#include <d3d9.h>

#include <array>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nfsu::d3dgl {

// Zeiger mit Zähler: wie ComPtr in gfx/com_ptr.h, aber für die Innenseite (kein Namensstreit mit dem Spielcode).
template <typename T>
class Ref {
public:
    Ref() = default;
    Ref(T* p) : p_(p) {  // NOLINT(google-explicit-constructor)
        if (p_) p_->AddRef();
    }
    Ref(const Ref& o) : p_(o.p_) {
        if (p_) p_->AddRef();
    }
    Ref(Ref&& o) noexcept : p_(std::exchange(o.p_, nullptr)) {}
    ~Ref() {
        if (p_) p_->Release();
    }
    Ref& operator=(Ref o) noexcept {
        std::swap(p_, o.p_);
        return *this;
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    void reset() { Ref().swap(*this); }
    void swap(Ref& o) noexcept { std::swap(p_, o.p_); }

private:
    T* p_ = nullptr;
};

// Zähler für ein Objekt, das sich bei 0 selbst löscht. Neu angelegt steht er auf 1 (wie bei COM).
template <typename Interface>
class Counted : public Interface {
public:
    ULONG AddRef() override { return ++refs_; }
    ULONG Release() override {
        const ULONG r = --refs_;
        if (r == 0) delete this;
        return r;
    }

protected:
    ~Counted() override = default;

private:
    ULONG refs_ = 1;
};

// Einfache Bedeutung eines Vertexelements -> fester Attributplatz.
inline int attrib_location(int usage, int index) {
    switch (usage) {
        case D3DDECLUSAGE_POSITION:
            return 0;
        case D3DDECLUSAGE_BLENDWEIGHT:
            return 1;
        case D3DDECLUSAGE_BLENDINDICES:
            return 2;
        case D3DDECLUSAGE_NORMAL:
            return 3;
        case D3DDECLUSAGE_COLOR:
            return index == 0 ? 4 : 5;
        case D3DDECLUSAGE_TEXCOORD:
            return 6 + (index & 7);
        default:
            return -1;
    }
}
constexpr int kAttribCount = 14;

struct Element {
    int stream = 0, offset = 0, type = 0, usage = 0, index = 0;
};

// GL-Fehler ins Log (nur mit NFSU_GL_DEBUG=1).
void gl_check(const char* where);
bool gl_debug();

class DeviceImpl;
}  // namespace nfsu::d3dgl
