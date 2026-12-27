// Shaderkette: die Header tragen den GLSL-Text und unter Windows Bytecode der erwarteten Version (vs_2_0 / ps_2_0).
#include "check.h"
#include "shader_code.h"
#include "shaders/flat_ps.h"
#include "shaders/flat_vs.h"

using nfsu::test::check;
using nfsu::test::is_pixel_shader;
using nfsu::test::is_vertex_shader;

NFSU_TEST(shader_bytecode_flat) {
    check(is_vertex_shader(g_flat_vs), "flat.vs: GLSL und vs_2_0");
    check(is_pixel_shader(g_flat_ps), "flat.ps: GLSL und ps_2_0");
}
