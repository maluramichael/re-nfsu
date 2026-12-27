#include "render/device.h"

#include "core/log.h"
#include "render/gl/gl_device.h"

#ifdef _WIN32
#include "render/d3d9/d3d9_device.h"
#endif

namespace nfsu::render {

uint64_t next_device_serial() {
    static uint64_t serial = 0;
    return ++serial;
}

// A new backend is a folder in engine/render/ with a create_device, a name in backend.h and a line here
// (docs/render-backends.md).
std::unique_ptr<Device> create_device(const DeviceDesc& desc) {
#ifdef _WIN32
    if (desc.backend == Backend::OpenGl) {
        DeviceDesc real = desc;
        real.allow_null = false;
        try {
            return gl::create_device(real);
        } catch (const NoDeviceError& e) {
            log_line("Renderer: opengl does not start (%s), d3d9 draws instead", e.what());
        }
    }
    return d3d9::create_device(desc);
#else
    if (desc.backend == Backend::Direct3D9) log_line("Renderer: d3d9 is for Windows only, opengl draws instead");
    return gl::create_device(desc);
#endif
}

}  // namespace nfsu::render
