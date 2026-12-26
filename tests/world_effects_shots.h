#pragma once
#include <string>

#include "gfx/gfx_device.h"

namespace nfsu {
class Device;
}

namespace nfsu::test {

bool save_texture(Device& device, GfxTexture* tex, const std::string& path);

}  // namespace nfsu::test
