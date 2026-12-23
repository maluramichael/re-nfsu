// Linux has no TextBitmap backend yet: the internal menu and autopilot overlay stay empty, as on POSIX before.
#include "platform/text_bitmap.h"

namespace nfsu {

struct TextBitmap::Impl {};

TextBitmap::TextBitmap(int width, int height, const TextFont&) : width_(width), height_(height) {
    impl_.reset();
}

TextBitmap::~TextBitmap() = default;

void TextBitmap::fill(const Area&, std::uint32_t) {}

void TextBitmap::text(int, int, const std::string&, std::uint32_t) {}

int TextBitmap::text_width(const std::string&) const {
    return 0;
}

int TextBitmap::line_height() const {
    return 0;
}

const std::uint32_t* TextBitmap::pixels() const {
    return nullptr;
}

}  // namespace nfsu
