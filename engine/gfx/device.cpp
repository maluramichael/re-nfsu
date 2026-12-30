#include "gfx/device.h"

#include "gfx/draw_helpers.h"

namespace nfsu {

Device::Device(HWND window, int width, int height, const DeviceOptions& options)
    : startup_(),
      device_(
          render::create_device({window, width, height, options.backend, options.without_gpu == WithoutGpu::NullDevice,
                                 options.look, options.reflections, options.vsync},
                                &startup_)) {}

Device::~Device() {
    gfx::notify_device_destroyed(device_.get());
}

}  // namespace nfsu
