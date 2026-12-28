// The scene targets of split screen (engine/fx/post_process), against every backend, each in a window that is never
// shown: two views, one above the other, each with a PostProcess of its own.
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "backend_device.h"
#include "check.h"
#include "core/background.h"
#include "fx/post_process.h"
#include "fx/speed_blur.h"
#include "platform/window.h"
#include "render/device.h"

using namespace nfsu;
using namespace nfsu::render;
using nfsu::test::check;

namespace {

constexpr int kWidth = 64, kHeight = 128, kHalf = kHeight / 2;
constexpr Viewport kTop{0, 0, kWidth, kHalf}, kBottom{0, kHalf, kWidth, kHalf};
constexpr uint32_t kBlack = 0xff000000u, kWhite = 0xffffffffu;
constexpr bool kHidden = false;

struct Lamp {  // a white square in the scene of one view
    int x = 0, y = 0, size = 0;
};

using Half = std::vector<uint8_t>;  // blue, green, red, alpha

struct Picture {
    Half top, bottom;
};

int brightest(const Half& half) {
    int most = 0;
    for (size_t i = 0; i < half.size(); ++i)
        if (i % 4 != 3) most = std::max(most, int(half[i]));
    return most;
}

int green_at(const Half& half, int x, int y) {
    return half.at((size_t(y) * kWidth + size_t(x)) * 4 + 1);
}

class SplitScreen {
public:
    explicit SplitScreen(Device& device) : device_(device), top_(&device), bottom_(&device) {}

    Picture draw(const Lamp& top, const Lamp& bottom, const fx::SpeedBlurFrame& bottom_blur) {
        check(device_.begin_frame(kBlack), "frame starts");
        draw_view(top_, kTop, top, {});
        draw_view(bottom_, kBottom, bottom, bottom_blur);
        std::vector<uint8_t> all;
        check(device_.read_back_buffer(all) && all.size() == size_t(kWidth) * kHeight * 4, "the picture can be read");
        device_.end_frame(false);
        all.resize(size_t(kWidth) * kHeight * 4);
        const auto middle = all.begin() + kWidth * kHalf * 4;
        return {{all.begin(), middle}, {middle, all.end()}};
    }

private:
    void draw_view(fx::PostProcess& post, const Viewport& area, const Lamp& lamp, const fx::SpeedBlurFrame& blur) {
        check(post.begin_scene_target(kBlack, area), "scene target");
        const RenderTarget* scene = device_.current_target();
        check(scene->width() == area.width && scene->height() == area.height, "the target has the size of the view");
        const StateSnapshot saved = device_.save_state();
        device_.set_scissor_enabled(true);
        device_.set_scissor(lamp.x, lamp.y, lamp.size, lamp.size);
        device_.clear(ClearPlanes::Color, kWhite);
        device_.restore_state(saved);
        post.apply_speed_blur(blur);
        post.apply_post();
        const Viewport after = device_.viewport();
        check(device_.current_target() == device_.back_buffer_target() && after.y == area.y &&
                  after.height == area.height,
              "then drawing goes on in the view");
    }

    Device& device_;
    fx::PostProcess top_, bottom_;
};

void two_views(Device& device) {
    const std::string look = device.look() == Look::Enhanced ? "enhanced: " : "original: ";
    SplitScreen screen(device);
    const Lamp none, above_border{24, kHalf - 16, 16}, middle{24, 24, 16};
    const fx::SpeedBlurFrame fast = fx::evaluate_speed_blur({0, 0, 125}, 125, 0);

    const Picture still = screen.draw(above_border, middle, {});
    check(green_at(still.top, 32, kHalf - 8) > 250 && green_at(still.bottom, 32, 32) > 250,
          look + "each lamp is in its own view");
    const Picture blurred = screen.draw(above_border, middle, fast);
    check(blurred.bottom != still.bottom, look + "speed blur changes the view of player 2");
    check(blurred.top == still.top, look + "and not one pixel of player 1");

    const Picture one_lamp = screen.draw(above_border, none, {});
    check(brightest(one_lamp.bottom) <= 1, look + "the light of one view does not reach the other");
    const bool glows = green_at(one_lamp.top, 20, kHalf - 8) > 1;
    check(glows == (device.look() == Look::Enhanced), look + "glow around the lamp in the enhanced look only");
}

}  // namespace

NFSU_TEST(split_screen_views_have_their_own_targets) {
#ifdef _WIN32
    constexpr std::array kBackends = {Backend::Direct3D9, Backend::OpenGl};
#else
    constexpr std::array kBackends = {Backend::OpenGl};
#endif
    set_background_mode();
    for (const Backend backend : kBackends)
        for (const Look look : {Look::Original, Look::Enhanced}) {
            const Window window("nfsu split post", kWidth, kHeight, kHidden);
            DeviceDesc desc{window.handle(), kWidth, kHeight, backend};
            desc.look = look;
            const std::unique_ptr<Device> device = test::backend_device(desc);
            two_views(*device);
        }
}
