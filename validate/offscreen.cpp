#include "offscreen.h"

#include <stdexcept>
#include <string>

namespace nfsu::validate {
namespace {
constexpr char kClassName[] = "nfsu_validate_hidden";
}

double Image::coverage(uint32_t background_rgb) const {
    if (rgb.empty()) return 0;
    const uint8_t r = uint8_t(background_rgb >> 16), g = uint8_t(background_rgb >> 8), b = uint8_t(background_rgb);
    size_t drawn = 0;
    for (size_t i = 0; i + 2 < rgb.size(); i += 3)
        if (rgb[i] != r || rgb[i + 1] != g || rgb[i + 2] != b) ++drawn;
    // NOLINTNEXTLINE(bugprone-integer-division): Pixelzahl, die Größe ist ein Vielfaches von 3
    return 100.0 * double(drawn) / double(rgb.size() / 3);
}

HiddenWindow::HiddenWindow(int width, int height) {
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = inst;
    wc.lpszClassName = kClassName;
    RegisterClassExA(&wc);  // zweiter Aufruf scheitert harmlos, die Klasse besteht dann schon
    // Nie gezeigt: D3D9 zeichnet im Fenstermodus auch in ein unsichtbares Fenster.
    hwnd_ = CreateWindowExA(0, kClassName, "nfsu_validate", WS_OVERLAPPEDWINDOW, 0, 0, width, height, nullptr, nullptr,
                            inst, nullptr);
    if (!hwnd_) throw std::runtime_error("verstecktes Fenster nicht anlegbar");
}

HiddenWindow::~HiddenWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
}

Offscreen::Offscreen(int width, int height)
    : width_(width),
      height_(height),
      window_(width, height),
      device_(std::make_unique<Device>(window_.handle(), width, height)) {}

bool Offscreen::begin(uint32_t clear_rgb) {
    return device_->begin_frame(0xff000000u | clear_rgb);
}

void Offscreen::end() {
    device_->end_frame(false);
}

Image Offscreen::capture() {
    std::vector<uint8_t> bgra;
    if (!device_->read_back_buffer(bgra)) throw std::runtime_error("Bildpuffer nicht lesbar");
    Image img;
    img.width = uint32_t(device_->width());
    img.height = uint32_t(device_->height());
    img.rgb.resize(bgra.size() / 4 * 3);
    for (size_t i = 0; i < bgra.size() / 4; ++i)
        for (size_t c = 0; c < 3; ++c) img.rgb[i * 3 + c] = bgra[i * 4 + 2 - c];
    return img;
}

}  // namespace nfsu::validate
