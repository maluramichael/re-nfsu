#include "gfx/lamp_shadow.h"

#include <stdexcept>

namespace nfsu {
namespace {
constexpr int kSize = 2048;  // LAMP_MAP_SIZE in shaders/lampshadow.hlsli
}  // namespace

bool LampShadow::supported(const render::Device& device) {
    return device.look() == render::Look::Enhanced && device.max_samples(render::Format::RGBA16F) > 0;
}

LampShadow::LampShadow(render::Device& device)
    : distances_(device.create_texture(render::target_desc(kSize, kSize, render::Format::RGBA16F))),
      depth_(device.create_texture(render::target_desc(kSize, kSize, render::Format::Depth24Stencil8))) {
    if (distances_ && depth_) target_ = device.create_render_target(distances_.get(), 0, depth_.get());
    if (!target_) throw std::runtime_error("Headlight shadows: no picture of 2048 x 2048");
}

void LampShadow::begin(render::Device& device) const {
    device.set_render_target(target_.get());
    device.clear(render::ClearPlanes::All, 0xffffffff);  // 1: nothing within 100 m
}

Mat4 LampShadow::clip(const Mat4& headlight_view_projection) {
    Mat4 middle = Mat4::identity();
    middle.m[0][0] = 2.0f;
    middle.m[1][1] = -2.0f;
    return headlight_view_projection * middle;
}

}  // namespace nfsu
