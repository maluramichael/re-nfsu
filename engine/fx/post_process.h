#pragma once
// Post-processing for the selected renderer backend.
#if NFSU_D3D9
#include "fx/post_process_d3d9.h"
namespace nfsu::fx {
using PostProcess = PostProcessD3D9;
}
#else
#include "fx/post_process_gl.h"
namespace nfsu::fx {
using PostProcess = PostProcessGl;
}
#endif
