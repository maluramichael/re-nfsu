// A Direct3D 9 device that refuses frames, without touching the screen: a back buffer no card can make lets the reset
// fail, and the device then is as unusable as after an exclusive full screen of another program.
#include <windows.h>

#include <chrono>
#include <stdexcept>
#include <string>

#include "check.h"
#include "gfx/device.h"
#include "platform/window.h"
#include "wait_for_frame.h"

using namespace nfsu;
using nfsu::test::begin_frame_when_ready;
using nfsu::test::check;

namespace {

constexpr int kImpossibleSize = 1 << 20;
constexpr int kWidth = 64, kHeight = 48;
constexpr bool kVisible = false;
constexpr char kDeviceProperty[] = "nfsu test device";  // the timer gets nothing but its window

void CALLBACK bring_back(HWND window, UINT, UINT_PTR timer, DWORD) {
    KillTimer(window, timer);
    static_cast<Device*>(GetPropA(window, kDeviceProperty))->resize(kWidth, kHeight);
}

}  // namespace

NFSU_TEST(wait_for_frame_device_comes_back) {
    Window window("nfsu wait for frame", kWidth, kHeight, kVisible);
    DeviceOptions options;
    options.backend = render::Backend::Direct3D9;
    Device device(window.handle(), kWidth, kHeight, options);

    device.resize(kImpossibleSize, kImpossibleSize);
    check(!device.begin_frame(0xff000000), "the device refuses a frame");
    std::string message;
    try {
        begin_frame_when_ready(window, device, 0xff000000, std::chrono::milliseconds(50));
    } catch (const std::runtime_error& e) {
        message = e.what();
    }
    check(message.find("no frame could be drawn") == 0, "a device that stays away is named: " + message);

    SetPropA(window.handle(), kDeviceProperty, &device);
    SetTimer(window.handle(), 1, 100, bring_back);
    begin_frame_when_ready(window, device, 0xff000000);
    device.end_frame(false);
    RemovePropA(window.handle(), kDeviceProperty);
    check(device.width() == kWidth && device.height() == kHeight, "the frame has the size of the device again");
}
