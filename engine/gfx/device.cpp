#include "gfx/device.h"

#include "gfx/draw_helpers.h"

namespace nfsu {

Device::Device(HWND window, int width, int height, WithoutGpu without_gpu)
    : device_(render::create_device({window, width, height, without_gpu == WithoutGpu::NullDevice})) {}

Device::~Device() {
    gfx::notify_device_destroyed(device_.get());
}

}  // namespace nfsu
