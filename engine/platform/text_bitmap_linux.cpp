// Text with the software renderer of anvil's launcher and its fonts, which are built into the program: a Linux system
// need not have any font. All faces are drawn in Archivo, which is about as wide as Arial, on the lines of Arial.
#include <cmath>

#include "platform/text_bitmap.h"
#include "re/launcher/canvas.h"

namespace nfsu {
namespace {

namespace ui = re::launcher::ui;

// Ascent and descent of Arial in em, so that a text stands on the same row as in the Windows build.
constexpr float kAscent = 0.905f;
constexpr float kDescent = 0.212f;

int whole_pixels(float value) {
    return int(std::lround(value));
}

}  // namespace

struct TextBitmap::Impl {
    ui::Canvas canvas;
    ui::TextStyle style;
    int ascent = 0;
    int descent = 0;
};

TextBitmap::TextBitmap(int width, int height, const TextFont& font)
    : width_(width), height_(height), impl_(std::make_unique<Impl>()) {
    const auto em = float(font.height);
    impl_->canvas.resize(width, height);
    impl_->canvas.clear(ui::rgb(0));
    impl_->style.face = font.bold ? ui::Face::Bold : ui::Face::Regular;
    impl_->style.size = em;
    impl_->ascent = whole_pixels(em * kAscent);
    impl_->descent = whole_pixels(em * kDescent);
}

TextBitmap::~TextBitmap() = default;

void TextBitmap::fill(const Area& area, std::uint32_t color) {
    impl_->canvas.rect({float(area.x), float(area.y), float(area.w), float(area.h)}, ui::rgb(color));
}

void TextBitmap::text(int x, int y, const std::string& utf8, std::uint32_t color) {
    impl_->canvas.text_at(float(x), float(y + impl_->ascent), utf8, impl_->style, ui::rgb(color));
}

int TextBitmap::text_width(const std::string& utf8) const {
    return int(std::ceil(impl_->canvas.text_width(utf8, impl_->style)));
}

int TextBitmap::line_height() const {
    return impl_->ascent + impl_->descent;
}

const std::uint32_t* TextBitmap::pixels() const {
    return impl_->canvas.data();
}

}  // namespace nfsu
