// The console gamma (docs/console-gamma.md): its curve, and the pass over the back buffer on every backend.
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "backend_device.h"
#include "check.h"
#include "core/background.h"
#include "fx/console_gamma.h"
#include "gfx/draw_helpers.h"
#include "platform/window.h"
#include "render/device.h"

using namespace nfsu;
using namespace nfsu::render;
using nfsu::test::check;

namespace {

constexpr int kSize = 256;  // one column per grey value
constexpr bool kHidden = false;
constexpr uint32_t kBlack = 0xff000000u;

// Red rises, green falls, blue stays: a mixed up channel shows.
std::array<uint8_t, 3> column_colour(int x) {
    return {uint8_t(x), uint8_t(255 - x), 100};
}

void draw_columns(Device& device) {
    device.set_scissor_enabled(true);
    for (int x = 0; x < device.width(); ++x) {
        const auto [r, g, b] = column_colour(x);
        device.set_scissor(x, 0, 1, device.height());
        device.clear(ClearPlanes::Color, kBlack | uint32_t(r) << 16 | uint32_t(g) << 8 | b);
    }
    device.set_scissor_enabled(false);
}

int wrong_pixels(Device& device) {
    const std::array<uint8_t, 256> table = fx::console_gamma_table();
    std::vector<uint8_t> shot;
    check(device.read_back_buffer(shot), "back buffer can be read");
    int wrong = 0;
    for (size_t i = 0; i + 3 < shot.size(); i += 4) {
        const auto [r, g, b] = column_colour(int(i / 4) % device.width());
        if (shot[i] != table[b] || shot[i + 1] != table[g] || shot[i + 2] != table[r]) ++wrong;
    }
    return wrong;
}

}  // namespace

NFSU_TEST(console_gamma_curve) {
    const std::array<uint8_t, 256> table = fx::console_gamma_table();
    // Worked out by hand from the formula of the widescreen fix.
    const std::array<std::array<int, 2>, 6> known = {{{0, 0}, {26, 12}, {64, 48}, {128, 116}, {191, 184}, {255, 255}}};
    for (const auto& [in, out] : known)
        check(table[size_t(in)] == out, "grey " + std::to_string(in) + " becomes " + std::to_string(out) + ", is " +
                                            std::to_string(table[size_t(in)]));
    for (size_t i = 1; i < table.size(); ++i)
        check(table[i] >= table[i - 1] && table[i] <= i, "rises and never brightens at " + std::to_string(i));
}

NFSU_TEST(render_console_gamma) {
#ifdef _WIN32
    constexpr std::array kBackends = {Backend::Direct3D9, Backend::OpenGl};
#else
    constexpr std::array kBackends = {Backend::OpenGl};
#endif
    set_background_mode();
    for (const Backend backend : kBackends) {
        const Window window("nfsu console gamma", kSize, kSize, kHidden);
        const std::unique_ptr<Device> device =
            test::backend_device({window.handle(), window.width(), window.height(), backend});
        fx::ConsoleGamma gamma;
        for (int frame = 0; frame < 2; ++frame) {  // the second one reuses what the first made
            check(device->begin_frame(kBlack), "frame starts");
            draw_columns(*device);
            gamma.apply(*device);
            const int wrong = wrong_pixels(*device);
            check(wrong == 0, std::string(backend_name(backend)) + ": " + std::to_string(wrong) + " wrong pixels");
            device->end_frame(false);
        }
        gfx::notify_device_destroyed(device.get());
    }
}
