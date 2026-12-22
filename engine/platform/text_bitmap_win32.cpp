// Text with GDI.
#include <windows.h>

#include <utility>

#include "platform/text_bitmap.h"

namespace nfsu {
namespace {

std::wstring wide_of(const std::string& utf8) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring wide(size_t(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), wide.data(), length);
    return wide;
}

COLORREF rgb_of(std::uint32_t color) {
    return RGB((color >> 16) & 255, (color >> 8) & 255, color & 255);
}

}  // namespace

struct TextBitmap::Impl {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HFONT font = nullptr;
    HGDIOBJ previous_bitmap = nullptr;
    HGDIOBJ previous_font = nullptr;
    void* bits = nullptr;

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;
    ~Impl() {
        if (previous_font) SelectObject(dc, previous_font);
        if (font) DeleteObject(font);
        if (previous_bitmap) SelectObject(dc, previous_bitmap);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
};

TextBitmap::TextBitmap(int width, int height, const TextFont& font) : width_(width), height_(height) {
    auto impl = std::make_unique<Impl>();
    impl->dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top row first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    impl->bitmap = CreateDIBSection(impl->dc, &info, DIB_RGB_COLORS, &impl->bits, nullptr, 0);
    if (!impl->bitmap) return;
    impl->previous_bitmap = SelectObject(impl->dc, impl->bitmap);
    impl->font = CreateFontW(-font.height, 0, 0, 0, font.bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, wide_of(font.face).c_str());
    impl->previous_font =
        SelectObject(impl->dc, impl->font ? static_cast<HGDIOBJ>(impl->font) : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(impl->dc, TRANSPARENT);
    impl_ = std::move(impl);
}

TextBitmap::~TextBitmap() = default;

void TextBitmap::fill(const Area& area, std::uint32_t color) {
    const RECT rect = {area.x, area.y, area.x + area.w, area.y + area.h};
    HBRUSH brush = CreateSolidBrush(rgb_of(color));
    FillRect(impl_->dc, &rect, brush);
    DeleteObject(brush);
}

void TextBitmap::text(int x, int y, const std::string& utf8, std::uint32_t color) {
    const std::wstring wide = wide_of(utf8);
    SetTextColor(impl_->dc, rgb_of(color));
    TextOutW(impl_->dc, x, y, wide.c_str(), int(wide.size()));
}

int TextBitmap::text_width(const std::string& utf8) const {
    const std::wstring wide = wide_of(utf8);
    SIZE size = {};
    GetTextExtentPoint32W(impl_->dc, wide.c_str(), int(wide.size()), &size);
    return int(size.cx);
}

int TextBitmap::line_height() const {
    TEXTMETRICW metrics = {};
    GetTextMetricsW(impl_->dc, &metrics);
    return int(metrics.tmHeight);
}

const std::uint32_t* TextBitmap::pixels() const {
    GdiFlush();
    return static_cast<const std::uint32_t*>(impl_->bits);
}

}  // namespace nfsu
