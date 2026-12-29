#include "fx/console_gamma.h"

#include <algorithm>
#include <cmath>
#include <exception>

#include "core/log.h"
#include "shaders/consolegamma_ps.h"

namespace nfsu::fx {
namespace {

// The numbers are those of the widescreen fix (ThirteenAG/WidescreenFixesPack, includes/postfx/postfx.fx,
// X360GammaApprox), fitted there to the output of the Xbox 360. Not measured on a console by us.
double console_gamma(double value) {
    constexpr double kDarkSlope = 0.541901;                    // the straight line near black
    constexpr double kPower = 1.13465, kPowerRise = 13.53054;  // the curve above, and how fast it leaves zero
    constexpr double kBlendSlope = 6.56649, kBlendStart = 0.311465;
    const double dark = kDarkSlope * value;
    const double bright = std::pow(value, kPower) * (1.0 - std::exp2(-kPowerRise * value));
    const double share = std::clamp(kBlendStart + kBlendSlope * value, 0.0, 1.0);  // of the curve, all from 0.105 on
    return dark + (bright - dark) * share;
}

}  // namespace

std::array<uint8_t, 256> console_gamma_table() {
    std::array<uint8_t, 256> table = {};
    for (size_t i = 0; i < table.size(); ++i)
        table[i] = static_cast<uint8_t>(std::lround(255.0 * console_gamma(double(i) / 255.0)));
    return table;
}

void ConsoleGamma::create(render::Device& device) {
    frame_ = gfx::make_color_target(device, render::target_desc(device.width(), device.height(), render::Format::BGRA8),
                                    nullptr);
    if (pass_) return;
    const std::array<uint8_t, 256> table = console_gamma_table();
    curve_ = device.create_texture({uint32_t(table.size()), 1, 1, render::Format::BGRA8});
    const render::TextureData data = curve_->lock();
    if (data.bits)
        std::transform(table.begin(), table.end(), static_cast<uint32_t*>(data.bits),
                       [](uint32_t level) { return 0xff000000u | level << 16 | level << 8 | level; });
    curve_->unlock();
    pass_ = std::make_unique<FilterPasses>(device, g_consolegamma_ps);
}

void ConsoleGamma::apply(render::Device& device) {
    if (failed_) return;
    const render::RenderTarget* have = frame_.target.get();
    if (!have || have->width() != device.width() || have->height() != device.height()) {
        try {
            create(device);
        } catch (const std::exception& e) {
            failed_ = true;
            log_line("Console gamma: not here (%s)", e.what());
            return;
        }
    }
    const render::StateSnapshot saved = device.save_state();
    render::RenderTarget& back = *device.back_buffer_target();
    device.set_scissor_enabled(false);
    device.copy_scaled(&back, {0, 0, back.width(), back.height()}, frame_.target.get());
    pass_->run(back, {frame_.color.get(), curve_.get(), nullptr, nullptr},
               {{}, centred(base_filter_quad(), back.width(), back.height())}, FilterBlend::Opaque);
    device.restore_state(saved);
}

}  // namespace nfsu::fx
