#pragma once
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>

#include "gfx/device.h"
#include "platform/window.h"

namespace nfsu::test {

// Begins a frame like the main loop of the game: Direct3D 9 refuses frames while the device is lost, which another
// program causes (exclusive full screen, a new screen mode, a locked screen), and has it back a moment later. A case
// that leaves such a frame out checks nothing. Throws when the device stays away.
inline void begin_frame_when_ready(Window& window, Device& device, uint32_t clear_argb,
                                   std::chrono::milliseconds patience = std::chrono::seconds(60)) {
    const auto give_up = std::chrono::steady_clock::now() + patience;
    while (!device.begin_frame(clear_argb)) {
        if (std::chrono::steady_clock::now() >= give_up)
            throw std::runtime_error("no frame could be drawn: the graphics device refused every one for " +
                                     std::to_string(patience.count()) + " ms");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        window.pump_messages();
    }
}

}  // namespace nfsu::test
