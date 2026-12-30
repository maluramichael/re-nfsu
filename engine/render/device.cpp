#include "render/device.h"

#include <exception>
#include <string>
#include <vector>

#include "core/log.h"
#if defined(NFSU_RENDER_OPENGL)
#include "render/gl/gl_device.h"
#endif
#if defined(NFSU_RENDER_D3D9)
#include "render/d3d9/d3d9_device.h"
#endif

namespace nfsu::render {

uint64_t next_device_serial() {
    static uint64_t serial = 0;
    return ++serial;
}

namespace {

std::unique_ptr<Device> create_backend(const DeviceDesc& desc) {
    switch (desc.backend) {
#if defined(NFSU_RENDER_D3D9)
        case Backend::Direct3D9:
            return d3d9::create_device(desc);
#endif
#if defined(NFSU_RENDER_OPENGL)
        case Backend::OpenGl:
            return gl::create_device(desc);
#endif
        default:
            break;
    }
    throw NoDeviceError(std::string("renderer ") + backend_name(desc.backend) + " is not built into this game");
}

void finish_startup(DeviceStartup& report, DeviceStartup* out, const std::unique_ptr<Device>& device,
                    const std::string& reason) {
    report.used = device->backend();
    report.fell_back = report.used != report.preferred;
    report.reason = reason;
    if (out) *out = report;
}

}  // namespace

// A new backend is a folder in engine/render/ with a create_device, a name in backend.h and a line here
// (docs/render-backends.md).
std::unique_ptr<Device> create_device(const DeviceDesc& desc, DeviceStartup* startup) {
    DeviceStartup report;
    report.requested = desc.backend;
    const BuiltBackends available = built_backends();
    if (available.count == 0) {
        report.reason = "no renderer is built into this game";
        if (startup) *startup = report;
        throw NoDeviceError(report.reason);
    }
    const Backend target = desc.backend == Backend::Auto ? default_backend() : desc.backend;
    report.preferred = target;
    std::string reason;
    if (!backend_built(target)) reason = std::string(backend_label(target)) + " is not built into this game";

    std::vector<Backend> order;
    if (backend_built(target)) order.push_back(target);
    for (const Backend backend : available)
        if (backend != target) order.push_back(backend);

    std::exception_ptr last_error;
    for (size_t i = 0; i < order.size(); ++i) {
        DeviceDesc attempt = desc;
        attempt.backend = order[i];
        attempt.allow_null = false;
        try {
            auto device = create_backend(attempt);
            finish_startup(report, startup, device, reason);
            if (report.fell_back || report.used != report.preferred)
                log_line("Renderer: %s does not start (%s), %s draws instead", backend_name(report.preferred),
                         reason.c_str(), backend_name(report.used));
            return device;
        } catch (const std::exception& e) {
            if (i == 0 && backend_built(target)) reason = e.what();
            last_error = std::current_exception();
            log_line("Renderer: %s does not start (%s)", backend_name(order[i]), e.what());
        }
    }

    // Unattended runs may take a device without rasterizer (NullDevice / Direct3D NULLREF) when every real one failed.
    if (desc.allow_null) {
        DeviceDesc attempt = desc;
        attempt.backend = order.empty() ? default_backend() : order.front();
        attempt.allow_null = true;
        try {
            auto device = create_backend(attempt);
            finish_startup(report, startup, device, reason);
            return device;
        } catch (const std::exception&) {
            last_error = std::current_exception();
        }
    }
    report.reason = reason;
    if (startup) *startup = report;
    if (last_error) std::rethrow_exception(last_error);
    throw NoDeviceError("no renderer available");
}

}  // namespace nfsu::render
