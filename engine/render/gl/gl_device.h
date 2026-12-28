#pragma once
#include <memory>

#include "render/device.h"

namespace nfsu::render::gl {

// Throws NoDeviceError without an OpenGL 3.3 core context, unless desc.allow_null is set.
std::unique_ptr<Device> create_device(const DeviceDesc& desc);

}  // namespace nfsu::render::gl
