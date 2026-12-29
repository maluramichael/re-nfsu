#pragma once
#include <stdexcept>

namespace nfsu::render {

// The system gives no graphics device just now (screen asleep or locked, no graphics card, no OpenGL). Tests and
// nfsu_validate then report "skipped" (re-playbook HANDBUCH.md section 22), every other error stays an error.
struct NoDeviceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace nfsu::render
