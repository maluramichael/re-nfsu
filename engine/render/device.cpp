#include "render/device.h"

#ifdef _WIN32
#include "render/d3d9/d3d9_device.h"
#else
#include "render/gl/gl_device.h"
#endif

namespace nfsu::render {

uint64_t next_device_serial() {
    static uint64_t serial = 0;
    return ++serial;
}

// A new backend is a folder in engine/render/ with a create_device and a line here (docs/render-backends.md).
std::unique_ptr<Device> create_device(const DeviceDesc& desc) {
#ifdef _WIN32
    return d3d9::create_device(desc);
#else
    return gl::create_device(desc);
#endif
}

}  // namespace nfsu::render
