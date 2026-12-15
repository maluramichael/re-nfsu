// Shaderkette: fxc hat die Bytecode-Header erzeugt und sie tragen die erwartete Version (vs_2_0 / ps_2_0).
#include "platform/os.h"

#include <cstring>
#include <string>

#include "check.h"
#include "shader_code.h"
#include "shaders/flat_ps.h"
#include "shaders/flat_vs.h"

using nfsu::test::check;
using nfsu::test::is_pixel_shader;
using nfsu::test::is_vertex_shader;

NFSU_TEST(shader_bytecode_flat) {
    // Windows: Versions-Token 0xFFFE0200 = vs_2_0, 0xFFFF0200 = ps_2_0 (D3D9-Shader-Bytecode); macOS: GLSL-Text.
    check(is_vertex_shader(g_flat_vs), "flat.vs: vs_2_0 bzw. GLSL-Vertexshader");
    check(is_pixel_shader(g_flat_ps), "flat.ps: ps_2_0 bzw. GLSL-Pixelshader");
}
