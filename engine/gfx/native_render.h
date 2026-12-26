#pragma once
// Small helpers shared by the native (non-D3D9) game rendering modules. Not part of the backend-neutral
// renderer: these just remove repeated program/buffer boilerplate from game modules.
#include <cstdint>
#include <initializer_list>
#include <memory>

#include "render/device.h"

namespace nfsu {
struct Solid;
}

namespace nfsu::gfx {

// Static vertex and index buffer with the data of a solid. Throws if one cannot be created.
void upload_solid(render::Device& device, const Solid& solid, std::unique_ptr<render::Buffer>& vertices,
                  std::unique_ptr<render::Buffer>& indices);

std::unique_ptr<render::Program> make_program(render::Device& device, const char* vs_source, const char* fs_source,
                                              std::initializer_list<render::AttributeBinding> attributes,
                                              std::initializer_list<render::UniformBlockBinding> uniform_blocks = {},
                                              std::initializer_list<render::SamplerBinding> samplers = {});

std::unique_ptr<render::Buffer> make_uniform_buffer(render::Device& device, uint32_t size);

render::SamplerDesc clamp_sampler(render::Filter filter, render::MipFilter mip = render::MipFilter::None);
render::SamplerDesc wrap_sampler(render::Filter filter, render::MipFilter mip = render::MipFilter::None);

// Copies a row-major D3D-style Mat4 into a std140 mat4 in the form the shaders expect: GLSL mat4 columns
// are the rows of the game matrix, so dot(v, column_i) computes v * M like the D3D shaders did.
void upload_mat4_row(float out[16], const float m[4][4]);

// Game modules cache GL resources per render device in static maps keyed by the device serial. Before a
// device's GL context goes away, Device calls notify_device_destroyed so those maps release their GL
// objects while the context is still current.
using DeviceCleanup = void (*)(const render::Device*);
void register_device_cleanup(DeviceCleanup cleanup);
void notify_device_destroyed(const render::Device* device);

}  // namespace nfsu::gfx
