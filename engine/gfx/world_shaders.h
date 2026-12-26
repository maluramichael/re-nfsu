#pragma once
// World shaders for the selected renderer backend.
#include "gfx/world_shaders_fwd.h"
#if NFSU_D3D9
#include "gfx/world_shaders_d3d9.h"
#else
#include "gfx/world_shaders_gl.h"
#endif
