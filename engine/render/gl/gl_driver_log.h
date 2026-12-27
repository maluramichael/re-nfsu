#pragma once
// Which OpenGL driver a run used, for the log of a bug report.
#include "render/gl/gl_api.h"

namespace nfsu::render::gl {

// Platform, driver, limits, extensions and environment overrides, only for the first device of the process.
void log_driver_once(const GlApi& gl);

}  // namespace nfsu::render::gl
