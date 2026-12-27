#pragma once
#include <memory>

#include "render/device.h"

namespace nfsu::render::d3d9 {

// Throws NoDeviceError when the graphics card gives none and desc.allow_null is not set.
std::unique_ptr<Device> create_device(const DeviceDesc& desc);

}  // namespace nfsu::render::d3d9
