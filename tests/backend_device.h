#pragma once
// A device of exactly the backend asked for, for the cases that run against every backend.
#include <memory>
#include <stdexcept>
#include <string>

#include "render/device.h"

namespace nfsu::test {

// On Windows a backend may be missing (XP and others without OpenGL 3.3): the case counts as skipped, so ask for
// Direct3D 9 first to have it checked anyway. Everywhere else OpenGL is all there is, and the case fails without it.
inline std::unique_ptr<render::Device> backend_device(const render::DeviceDesc& desc) {
    const std::string name = render::backend_name(desc.backend);
#ifdef _WIN32
    std::unique_ptr<render::Device> device = render::create_device(desc);
    if (device->backend() != desc.backend) throw render::NoDeviceError(name + " does not start here");
    return device;
#else
    try {
        return render::create_device(desc);
    } catch (const render::NoDeviceError& e) {
        // Not a NoDeviceError any more: that would only skip the case (check.h).
        throw std::runtime_error(name + " has to start here: " + e.what());
    }
#endif
}

}  // namespace nfsu::test
