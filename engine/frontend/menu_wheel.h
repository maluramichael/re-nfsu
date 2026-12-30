#pragma once
// The wheel while no race is loaded: the menus hold it in the middle with the spring of the pause menu. Speed.exe 1.4
// polls the controllers in the menus too and plays the spring there (0x405980, docs/module-input.md).
#include <functional>
#include <memory>
#include <utility>

#include "game/player_input.h"

namespace nfsu::frontend {

class MenuWheel {
public:
    using OpenDevice = std::function<std::unique_ptr<InputSource>()>;
    explicit MenuWheel(OpenDevice open) : open_(std::move(open)) {}

    // Once per frame. on: vibration is switched on and a person plays. Off closes the device, which ends the spring.
    void update(bool on);

private:
    OpenDevice open_;
    std::unique_ptr<InputSource> device_;
};

}  // namespace nfsu::frontend
