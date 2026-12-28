#include "fx/glow.h"

#include <algorithm>

#include "shaders/filter_ps.h"
#include "shaders/glowbright_ps.h"
#include "shaders/glowcompose_ps.h"

namespace nfsu::fx {
namespace {

constexpr float kThreshold = 0.8f;    // brightness, 1 is the white of the screen
constexpr float kStrength = 0.45f;    // of the glow on the scene
constexpr float kWiderLevel = 0.75f;  // what each larger circle of light keeps
constexpr float kNoise = 1.0f / 255.0f;

// The four taps lie reach texels of the source around the centre of the pixel.
FilterQuad four_taps(const render::RenderTarget& target, const render::Texture& source, float reach) {
    FilterQuad quad = centred(base_filter_quad(), target.width(), target.height());
    const float ru = reach / float(source.width()), rv = reach / float(source.height());
    constexpr std::array<std::array<float, 2>, 4> kCorners = {{{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};
    for (FilterVertex& v : quad)
        for (size_t tap = 0; tap < kCorners.size(); ++tap) {
            v.uv[tap][0] += kCorners[tap][0] * ru;
            v.uv[tap][1] += kCorners[tap][1] * rv;
        }
    return quad;
}

FilterWeights parameters(float x, float y) {
    FilterWeights w = {};
    w[0] = x;
    w[1] = y;
    return w;
}

FilterWeights average(float brightness) {
    FilterWeights w;
    w.fill(0.25f * brightness);
    return w;
}

FilterPasses::Sources four(render::Texture* source) {
    return {source, source, source, source};
}

}  // namespace

Glow::Glow(render::Device& device)
    : device_(device),
      bright_(device, g_glowbright_ps),
      taps_(device, g_filter_ps),
      compose_(device, g_glowcompose_ps) {}

void Glow::create_levels(const render::Texture& scene) {
    width_ = scene.width();
    height_ = scene.height();
    int width = int(width_), height = int(height_);
    for (gfx::ColorTarget& level : levels_) {
        width = std::max(1, width / 2);
        height = std::max(1, height / 2);
        level = gfx::make_color_target(device_, render::target_desc(width, height, scene.format()), nullptr);
    }
}

void Glow::compose(render::Texture& scene, render::RenderTarget& target, const render::Viewport& area) {
    if (scene.width() != width_ || scene.height() != height_) create_levels(scene);
    render::RenderTarget& first = *levels_[0].target;
    bright_.run(first, four(&scene), {parameters(kThreshold, 0), four_taps(first, scene, 1.0f)}, FilterBlend::Opaque);
    for (size_t i = 1; i < levels_.size(); ++i) {
        render::Texture* source = levels_[i - 1].color.get();
        render::RenderTarget& smaller = *levels_[i].target;
        taps_.run(smaller, four(source), {average(1.0f), four_taps(smaller, *source, 1.0f)}, FilterBlend::Opaque);
    }
    for (size_t i = levels_.size() - 1; i > 0; --i) {
        render::Texture* source = levels_[i].color.get();
        render::RenderTarget& larger = *levels_[i - 1].target;
        taps_.run(larger, four(source), {average(kWiderLevel), four_taps(larger, *source, 0.5f)}, FilterBlend::Add);
    }
    compose_.run(target, {&scene, levels_[0].color.get(), nullptr, nullptr},
                 {parameters(kStrength, kNoise), centred(base_filter_quad(), area.width, area.height), area},
                 FilterBlend::Opaque);
}

}  // namespace nfsu::fx
