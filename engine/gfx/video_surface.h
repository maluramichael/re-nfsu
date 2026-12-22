#pragma once
// Ein Bild, das sich jeden Takt ändern kann (Filme): Textur in D3DPOOL_MANAGED (übersteht ein Reset) und ein
// Rechteck, das sie linear gefiltert in ein Zielrechteck des Bildpuffers zieht.
#include <d3d9.h>

#include <cstdint>

#include "gfx/com_ptr.h"
#include "gfx/viewport.h"

namespace nfsu {

class VideoSurface {
public:
    // Maße als Zweierpotenzen (512 x 256, 512 x 512 bei den Filmen). Wirft, wenn die Textur nicht geht.
    VideoSurface(IDirect3DDevice9* device, int width, int height);

    // Sperrt die Textur und gibt Zeiger und Zeilenabstand (32 Bit je Pixel). false: jetzt nicht möglich.
    bool lock(uint8_t*& pixels, int& pitch);
    void unlock();
    // Copies a picture of the size of the texture (width * height pixels). false: not possible now.
    bool upload(const uint32_t* pixels, int width, int height);

    // Zwischen begin_frame und end_frame, mit fester Pipeline. u0: linker Teil der Textur, der wegbleibt (0..1).
    void draw(const ScreenRect& target, float u0 = 0);

private:
    IDirect3DDevice9* device_;
    ComPtr<IDirect3DTexture9> texture_;
};

}  // namespace nfsu
