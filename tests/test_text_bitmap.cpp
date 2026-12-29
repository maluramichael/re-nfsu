// Text of the internal menu and of the autopilot display (platform/text_bitmap.h). The expected widths and line
// heights were measured with GDI on Windows 11; the Mac has to place the text the same way. Linux draws another font on
// the same lines (text_bitmap_linux.cpp), its widths only have to stay close: the menu is laid out for Arial.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "check.h"
#include "platform/text_bitmap.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct Width {
    const char* text;
    int pixels;
};

#if defined(_WIN32) || defined(__APPLE__)
constexpr int kWidthTolerance = 0;
constexpr int kOverlayLine = 36;  // Tahoma 30 bold
#else
constexpr int kWidthTolerance = 5;
constexpr int kOverlayLine = 33;  // the line of Arial, for every font
#endif

// Tolerance 0: exactly the width of GDI.
void check_widths(const TextBitmap& bitmap, std::initializer_list<Width> expected, int tolerance) {
    for (const Width& e : expected) {
        const int width = bitmap.text_width(e.text);
        check(std::abs(width - e.pixels) <= tolerance,
              std::string(e.text) + ": " + std::to_string(width) + " instead of " + std::to_string(e.pixels));
    }
}

struct Bounds {
    int left = 1 << 20, top = 1 << 20, right = -1, bottom = -1;
};

// The pixels that differ from the background.
Bounds bounds_of(const TextBitmap& bitmap, std::uint32_t background) {
    Bounds b;
    for (int y = 0; y < bitmap.height(); ++y)
        for (int x = 0; x < bitmap.width(); ++x) {
            const std::uint32_t pixel = bitmap.pixels()[size_t(y) * size_t(bitmap.width()) + size_t(x)];
            if ((pixel & 0xFFFFFF) == background) continue;
            b = {(std::min)(b.left, x), (std::min)(b.top, y), (std::max)(b.right, x), (std::max)(b.bottom, y)};
        }
    return b;
}

}  // namespace

NFSU_TEST(text_bitmap_metrics) {
    const TextBitmap menu(64, 64, {"Arial", 15});
    check(menu.ok(), "menu font");
    check(menu.line_height() == 17, "Arial 15: line height 17");
    check_widths(menu,
                 {{"", 0},
                  {"Interface", 56},
                  {"Window mode", 94},
                  {"1920 x 1080", 79},
                  {"Save career now", 110},
                  {"Zur\xC3\xBC"
                   "ck",
                   44},
                  {"AVATAR To", 77}},
                 kWidthTolerance);
    const TextBitmap overlay(64, 64, {"Tahoma", 30, true});
    check(overlay.ok(), "overlay font");
    check(overlay.line_height() == kOverlayLine, "line height of the overlay");
#if defined(_WIN32) || defined(__APPLE__)
    check_widths(overlay, {{"Rennen 12/112, Hilfen: 1", 382}, {"Hauptmen\xC3\xBC", 176}, {"Circuit 1/3: Fahrt", 261}},
                 kWidthTolerance);
#else
    check(overlay.text_width("Rennen 12/112, Hilfen: 1") <= 382, "no wider than Tahoma, so it fits its texture");
#endif
}

NFSU_TEST(text_bitmap_draws) {
    TextBitmap bitmap(128, 64, {"Arial", 15});
    check(bitmap.ok(), "bitmap");
    check(bounds_of(bitmap, 0).right < 0, "starts black");
    bitmap.fill({0, 0, 128, 64}, 0xFF101018u);
    check(bounds_of(bitmap, 0x101018).right < 0, "filled with exactly this color");
    bitmap.fill({3, 5, 10, 4}, 0xE0FF8040u);
    const Bounds box = bounds_of(bitmap, 0x101018);
    check(box.left == 3 && box.top == 5 && box.right == 12 && box.bottom == 8, "rectangle from the top left");
    check((bitmap.pixels()[5 * 128 + 3] & 0xFFFFFF) == 0xFF8040, "color of the rectangle");

    bitmap.fill({0, 0, 128, 64}, 0);
    bitmap.text(20, 30, "Hg", 0xFFFFFF00u);
    const Bounds text = bounds_of(bitmap, 0);
    // The H starts in row 33 on both systems. The g ends in row 46, on the Mac with a faint trace of anti-aliasing
    // in 47.
    check(text.left >= 20 && text.right <= 20 + bitmap.text_width("Hg"), "text within its width");
    check(text.top == 33 && (text.bottom == 46 || text.bottom == 47), "text on its line");
    bool blue = false;
    for (int i = 0; i < 128 * 64; ++i) blue = blue || (bitmap.pixels()[i] & 0xFF) != 0;
    check(!blue, "yellow text, gray levels without color fringes");
}
