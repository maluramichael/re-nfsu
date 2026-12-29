#include "gfx/device.h"

#include "gfx/draw_helpers.h"

namespace nfsu {

Device::Device(HWND window, int width, int height, const DeviceOptions& options)
    : device_(
          render::create_device({window, width, height, options.backend, options.without_gpu == WithoutGpu::NullDevice,
                                 options.look, options.reflections})) {}

Device::~Device() {
    gfx::notify_device_destroyed(device_.get());
}

}  // namespace nfsu
