#include "gfx/native_render.h"

#ifndef _WIN32
#include <stdexcept>
#include <vector>

namespace nfsu::gfx {
namespace {

std::vector<DeviceCleanup>& device_cleanups() {
    static std::vector<DeviceCleanup> list;
    return list;
}

}  // namespace

void register_device_cleanup(DeviceCleanup cleanup) {
    device_cleanups().push_back(cleanup);
}

void notify_device_destroyed(const render::Device* device) {
    if (!device) return;
    for (DeviceCleanup cleanup : device_cleanups()) cleanup(device);
}

std::unique_ptr<render::Program> make_program(render::Device& device, const char* vs_source, const char* fs_source,
                                              std::initializer_list<render::AttributeBinding> attributes,
                                              std::initializer_list<render::UniformBlockBinding> uniform_blocks,
                                              std::initializer_list<render::SamplerBinding> samplers) {
    auto vs = device.create_shader(render::ShaderStage::Vertex, vs_source);
    auto fs = device.create_shader(render::ShaderStage::Fragment, fs_source);
    render::ProgramDesc desc;
    desc.vertex = vs.get();
    desc.fragment = fs.get();
    desc.attributes.assign(attributes.begin(), attributes.end());
    desc.uniform_blocks.assign(uniform_blocks.begin(), uniform_blocks.end());
    desc.samplers.assign(samplers.begin(), samplers.end());
    // The program keeps the linked object alive after the shader objects are deleted.
    return device.create_program(desc);
}

std::unique_ptr<render::Buffer> make_uniform_buffer(render::Device& device, uint32_t size) {
    render::BufferDesc desc;
    desc.size = size;
    desc.kind = render::BufferKind::Uniform;
    desc.usage = render::BufferUsage::Dynamic;
    return device.create_buffer(desc);
}

render::SamplerDesc clamp_sampler(render::Filter filter, render::MipFilter mip) {
    render::SamplerDesc s;
    s.address_u = s.address_v = s.address_w = render::AddressMode::Clamp;
    s.min_filter = s.mag_filter = filter;
    s.mip_filter = mip;
    return s;
}

render::SamplerDesc wrap_sampler(render::Filter filter, render::MipFilter mip) {
    render::SamplerDesc s;
    s.address_u = s.address_v = s.address_w = render::AddressMode::Wrap;
    s.min_filter = s.mag_filter = filter;
    s.mip_filter = mip;
    return s;
}

void upload_mat4_row(float out[16], const float m[4][4]) {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) out[r * 4 + c] = m[c][r];
}

}  // namespace nfsu::gfx
#endif
