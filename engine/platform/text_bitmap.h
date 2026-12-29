#pragma once
// A 32 bit picture with text and filled rectangles, for the texts that do not come from the game (internal menu,
// display of the autopilot). One implementation per platform: GDI on Windows (text_bitmap_win32.cpp), Core Text on
// macOS (text_bitmap_mac.cpp), the canvas of anvil on Linux (text_bitmap_linux.cpp). The first two place the text by
// the rules of GDI: whole pixels, no kerning. Linux has a font of its own, there widths differ by a few pixels.
#include <cstdint>
#include <memory>
#include <string>

namespace nfsu {

struct TextFont {
    const char* face = "";  // of Windows and macOS, Linux always draws Archivo
    int height = 0;         // em size in pixels
    bool bold = false;
};

class TextBitmap {
public:
    struct Area {
        int x = 0, y = 0, w = 0, h = 0;
    };

    // Starts black.
    TextBitmap(int width, int height, const TextFont& font);
    ~TextBitmap();
    TextBitmap(const TextBitmap&) = delete;
    TextBitmap& operator=(const TextBitmap&) = delete;
    TextBitmap(TextBitmap&&) = delete;
    TextBitmap& operator=(TextBitmap&&) = delete;

    bool ok() const { return impl_ != nullptr; }
    int width() const { return width_; }
    int height() const { return height_; }

    // Only call these if ok(). Colors are 0xAARRGGBB, the alpha is ignored. Texts are one line of UTF-8.
    void fill(const Area& area, std::uint32_t color);
    void text(int x, int y, const std::string& utf8, std::uint32_t color);  // x, y: top left of the line
    int text_width(const std::string& utf8) const;
    int line_height() const;
    // width * height pixels (X8R8G8B8), top row first.
    const std::uint32_t* pixels() const;

private:
    struct Impl;
    int width_ = 0;
    int height_ = 0;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nfsu
