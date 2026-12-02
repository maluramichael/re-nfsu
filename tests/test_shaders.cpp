// Shaderkette: fxc hat die Bytecode-Header erzeugt und sie tragen die erwartete Version (vs_2_0 / ps_2_0).
#include <windows.h>

#include <cstring>
#include <string>

#include "check.h"
#include "shaders/flat_ps.h"
#include "shaders/flat_vs.h"

using nfsu::test::check;

NFSU_TEST(shader_bytecode_flat) {
    DWORD vs = 0, ps = 0;
    std::memcpy(&vs, g_flat_vs, 4);
    std::memcpy(&ps, g_flat_ps, 4);
    // Versions-Token: 0xFFFE0200 = vs_2_0, 0xFFFF0200 = ps_2_0 (D3D9-Shader-Bytecode).
    check(vs == 0xFFFE0200u, "flat.vs: Versions-Token vs_2_0");
    check(ps == 0xFFFF0200u, "flat.ps: Versions-Token ps_2_0");
}
