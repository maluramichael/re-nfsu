#pragma once
// Eine 32-Bit-Bitmap mit GDI-Gerätekontext zum Zeichnen von Text und Flächen, die danach in eine VideoSurface-Textur
// kopiert wird (Anzeige des Autopiloten, internes Menü). Zeilen laufen von oben nach unten.
#include <windows.h>

namespace nfsu {
class VideoSurface;
}

namespace nfsu::app {

class GdiBitmap {
public:
    GdiBitmap(int width, int height);
    ~GdiBitmap();
    GdiBitmap(const GdiBitmap&) = delete;
    GdiBitmap& operator=(const GdiBitmap&) = delete;
    GdiBitmap(GdiBitmap&&) = delete;
    GdiBitmap& operator=(GdiBitmap&&) = delete;

    bool ok() const { return bitmap_ != nullptr; }
    HDC dc() const { return dc_; }
    // Wartet auf GDI und kopiert alle Pixel in die Textur (gleiche Maße). false, wenn sie sich nicht sperren lässt.
    bool upload(VideoSurface& surface) const;

private:
    int width_;
    int height_;
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ previous_ = nullptr;
    void* bits_ = nullptr;
};

}  // namespace nfsu::app
