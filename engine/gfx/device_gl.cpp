#include "gfx/device.h"

#include <stdexcept>
#include <string>
#include <vector>

#include "core/log.h"
#include "gfx/native_render.h"
#include "platform/gl_context.h"
#include "render/device.h"

namespace nfsu {

Device::Device(HWND window, int width, int height, WithoutGpu without_gpu) : width_(width), height_(height) {
    context_ = platform::gl_create_context(window);
    const bool null_ok = without_gpu == WithoutGpu::NullDevice;
    if (!context_) {
        if (!null_ok) throw NoDeviceError("Kein OpenGL-4.1-Core-Kontext verfuegbar");
        log_line("Grafik: kein OpenGL-Kontext, Gerät ohne Rastern");
    }
    try {
        device_ = render::create_device(null_ok && !context_);
        device_->resize(width_, height_);
    } catch (...) {
        // constructor failed: the destructor will not run, release the GL context and device resources here
        if (device_) {
            gfx::notify_device_destroyed(device_.get());
            device_.reset();
        }
        if (context_) {
            platform::gl_destroy_context(context_);
            context_ = nullptr;
        }
        throw;
    }
}

Device::~Device() {
    if (device_) gfx::notify_device_destroyed(device_.get());
    device_.reset();
    if (context_) platform::gl_destroy_context(context_);
}

bool Device::begin_frame(uint32_t clear_argb) {
    return device_->begin_frame(clear_argb);
}

void Device::end_frame(bool present) {
    device_->end_frame(present);
}

void Device::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    width_ = width;
    height_ = height;
    device_->resize(width, height);
}

bool Device::set_windowed(int width, int height) {
    exclusive_ = false;
    resize(width, height);
    return true;
}

bool Device::find_mode(int, int, DisplayMode&) const {
    return false;
}

bool Device::set_exclusive(const DisplayMode&) {
    return false;
}

bool Device::read_back_buffer(std::vector<uint8_t>& bgra) {
    return device_->read_back_buffer(bgra);
}

bool Device::save_screenshot(const std::string& path) {
    return device_->save_screenshot(path);
}
}  // namespace nfsu
