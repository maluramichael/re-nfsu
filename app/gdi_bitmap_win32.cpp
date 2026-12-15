#include "gdi_bitmap_win32.h"

#include <cstdint>
#include <cstring>

#include "gfx/video_surface.h"

namespace nfsu::app {

GdiBitmap::GdiBitmap(int width, int height) : width_(width), height_(height), dc_(CreateCompatibleDC(nullptr)) {
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // oben nach unten
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
    if (bitmap_) previous_ = SelectObject(dc_, bitmap_);
}

GdiBitmap::~GdiBitmap() {
    if (previous_) SelectObject(dc_, previous_);
    if (bitmap_) DeleteObject(bitmap_);
    if (dc_) DeleteDC(dc_);
}

bool GdiBitmap::upload(VideoSurface& surface) const {
    GdiFlush();
    uint8_t* pixels = nullptr;
    int pitch = 0;
    if (!surface.lock(pixels, pitch)) return false;
    for (int y = 0; y < height_; ++y)
        std::memcpy(pixels + y * pitch, static_cast<const uint8_t*>(bits_) + size_t(y) * size_t(width_) * 4,
                    size_t(width_) * 4);
    surface.unlock();
    return true;
}

}  // namespace nfsu::app
