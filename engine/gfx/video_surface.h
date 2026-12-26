#pragma once
// Ein Bild, das sich jeden Takt ändern kann (Filme): Textur in D3DPOOL_MANAGED (übersteht ein Reset) und ein
// Rechteck, das sie linear gefiltert in ein Zielrechteck des Bildpuffers zieht.
#include <cstdint>
#include <memory>

#include "gfx/gfx_device.h"
#include "gfx/viewport.h"
#if NFSU_D3D9
#include "gfx/com_ptr.h"
#endif

namespace nfsu {
#if !NFSU_D3D9
namespace gfx {
class SpriteRenderer;
}
#endif

class VideoSurface {
public:
    // Maße als Zweierpotenzen (512 x 256, 512 x 512 bei den Filmen). Wirft, wenn die Textur nicht geht.
    VideoSurface(GfxDevice* device, int width, int height);
    ~VideoSurface();
    VideoSurface(const VideoSurface&) = delete;
    VideoSurface& operator=(const VideoSurface&) = delete;
    VideoSurface(VideoSurface&&) = delete;
    VideoSurface& operator=(VideoSurface&&) = delete;

    // Sperrt die Textur und gibt Zeiger und Zeilenabstand (32 Bit je Pixel). false: jetzt nicht möglich.
    bool lock(uint8_t*& pixels, int& pitch);
    void unlock();
    // Copies a picture of the size of the texture (width * height pixels). false: not possible now.
    bool upload(const uint32_t* pixels, int width, int height);

    // Zwischen begin_frame und end_frame, mit fester Pipeline. u0: linker Teil der Textur, der wegbleibt (0..1).
    void draw(const ScreenRect& target, float u0 = 0);

private:
    GfxDevice* device_;
#if NFSU_D3D9
    ComPtr<IDirect3DTexture9> texture_;
#else
    std::unique_ptr<GfxTexture> texture_;
    std::unique_ptr<gfx::SpriteRenderer> sprite_;
#endif
};

}  // namespace nfsu
