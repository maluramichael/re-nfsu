// Text with Core Text, placed like GDI places it: every glyph starts on a whole pixel, with the advance the font names
// for this size (table hdmx) or the rounded one, no kerning. Widths are then the ones of the Windows build. Arial and
// Tahoma are part of macOS.
#include <CoreText/CoreText.h>

#include <cmath>
#include <type_traits>
#include <utility>
#include <vector>

#include "platform/text_bitmap.h"

namespace nfsu {
namespace {

struct Release {
    void operator()(CFTypeRef object) const { CFRelease(object); }
};
template <typename Ref>
using Owned = std::unique_ptr<std::remove_pointer_t<Ref>, Release>;

Owned<CFStringRef> string_of(const std::string& utf8) {
    return Owned<CFStringRef>(CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(utf8.data()),
                                                      CFIndex(utf8.size()), kCFStringEncodingUTF8, false));
}

Owned<CTFontRef> font_of(const TextFont& wanted) {
    const Owned<CFStringRef> face = string_of(wanted.face);
    Owned<CTFontRef> font(CTFontCreateWithName(face.get(), wanted.height, nullptr));
    if (!wanted.bold) return font;
    Owned<CTFontRef> bold(
        CTFontCreateCopyWithSymbolicTraits(font.get(), 0, nullptr, kCTFontTraitBold, kCTFontTraitBold));
    return bold ? std::move(bold) : std::move(font);
}

// Advances in whole pixels per glyph from the table hdmx: a header (version, number of records, bytes per record, big
// endian), then per size one record of size, largest advance and one byte per glyph. Empty: the size is not listed.
std::vector<std::uint8_t> device_advances(CTFontRef font, int size) {
    const Owned<CFDataRef> table(CTFontCopyTable(font, kCTFontTableHdmx, kCTFontTableOptionNoOptions));
    if (!table) return {};
    const UInt8* bytes = CFDataGetBytePtr(table.get());
    const auto length = static_cast<size_t>(CFDataGetLength(table.get()));
    if (length < 8) return {};
    const size_t count = size_t(bytes[2]) << 8 | bytes[3];
    const size_t stride = size_t(bytes[4]) << 24 | size_t(bytes[5]) << 16 | size_t(bytes[6]) << 8 | bytes[7];
    const auto glyphs = static_cast<size_t>(CTFontGetGlyphCount(font));
    if (stride < glyphs + 2) return {};
    for (size_t i = 0; i < count && 8 + (i + 1) * stride <= length; ++i) {
        const UInt8* record = bytes + 8 + i * stride;
        if (record[0] == size) return {record + 2, record + 2 + glyphs};
    }
    return {};
}

struct Line {
    std::vector<CGGlyph> glyphs;
    std::vector<CGPoint> positions;  // from the start of the line, on the baseline
    int width = 0;
};

Line line_of(CTFontRef font, const std::vector<std::uint8_t>& device, const std::string& utf8) {
    Line line;
    const Owned<CFStringRef> string = string_of(utf8);
    if (!string) return line;  // not UTF-8
    const CFIndex length = CFStringGetLength(string.get());
    if (length == 0) return line;
    std::vector<UniChar> characters(static_cast<size_t>(length));
    CFStringGetCharacters(string.get(), CFRangeMake(0, length), characters.data());
    line.glyphs.resize(characters.size());
    CTFontGetGlyphsForCharacters(font, characters.data(), line.glyphs.data(), length);
    std::vector<CGSize> advances(characters.size());
    CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, line.glyphs.data(), advances.data(), length);
    for (size_t i = 0; i < advances.size(); ++i) {
        const CGGlyph glyph = line.glyphs[i];
        line.positions.push_back(CGPointMake(line.width, 0));
        line.width += glyph < device.size() ? device[glyph] : int(std::lround(advances[i].width));
    }
    return line;
}

}  // namespace

struct TextBitmap::Impl {
    std::vector<std::uint32_t> pixels;
    Owned<CGContextRef> context;
    Owned<CTFontRef> font;
    std::vector<std::uint8_t> advances;
    int ascent = 0;
    int descent = 0;

    void set_color(std::uint32_t color) const {
        CGContextSetRGBFillColor(context.get(), ((color >> 16) & 255) / 255.0, ((color >> 8) & 255) / 255.0,
                                 (color & 255) / 255.0, 1);
    }
};

TextBitmap::TextBitmap(int width, int height, const TextFont& font) : width_(width), height_(height) {
    auto impl = std::make_unique<Impl>();
    impl->pixels.resize(size_t(width) * size_t(height));
    const Owned<CGColorSpaceRef> colors(CGColorSpaceCreateDeviceRGB());
    impl->context.reset(CGBitmapContextCreate(
        impl->pixels.data(), size_t(width), size_t(height), 8, size_t(width) * 4, colors.get(),
        static_cast<CGBitmapInfo>(kCGImageAlphaNoneSkipFirst) | static_cast<CGBitmapInfo>(kCGBitmapByteOrder32Little)));
    impl->font = font_of(font);
    if (!impl->context || !impl->font) return;
    impl->advances = device_advances(impl->font.get(), font.height);
    impl->ascent = int(std::lround(CTFontGetAscent(impl->font.get())));
    impl->descent = int(std::lround(CTFontGetDescent(impl->font.get())));
    CGContextSetShouldSmoothFonts(impl->context.get(), false);  // gray levels only, without the bolder strokes
    impl_ = std::move(impl);
}

TextBitmap::~TextBitmap() = default;

void TextBitmap::fill(const Area& area, std::uint32_t color) {
    impl_->set_color(color);
    // y runs upwards
    CGContextFillRect(impl_->context.get(), CGRectMake(area.x, height_ - area.y - area.h, area.w, area.h));
}

void TextBitmap::text(int x, int y, const std::string& utf8, std::uint32_t color) {
    Line line = line_of(impl_->font.get(), impl_->advances, utf8);
    for (CGPoint& position : line.positions) {
        position.x += x;
        position.y = height_ - y - impl_->ascent;
    }
    impl_->set_color(color);
    CTFontDrawGlyphs(impl_->font.get(), line.glyphs.data(), line.positions.data(), line.glyphs.size(),
                     impl_->context.get());
}

int TextBitmap::text_width(const std::string& utf8) const {
    return line_of(impl_->font.get(), impl_->advances, utf8).width;
}

int TextBitmap::line_height() const {
    return impl_->ascent + impl_->descent;
}

const std::uint32_t* TextBitmap::pixels() const {
    CGContextFlush(impl_->context.get());
    return impl_->pixels.data();
}

}  // namespace nfsu
