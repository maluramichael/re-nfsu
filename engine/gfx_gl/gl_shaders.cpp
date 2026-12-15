// GLSL-Vorspann für alle Shader und die Shader der festen Pipeline (Direct3D 9 ohne Shader: SetFVF, Transformationen,
// Licht, Texturstufe 0). Die Shader der Effekte selbst liegen in shaders/gl/ (GLSL-Fassungen der HLSL-Dateien).
#include "gl_resources.h"

namespace nfsu::d3dgl {

// Gemeinsam für jeden Vertexshader: Konstantenfeld, die drei Korrekturen von Direct3D auf OpenGL (siehe
// gl_internal.h) und die festen Attributplätze (attrib_location).
std::string vertex_prelude() {
    return R"GLSL(
uniform vec4 vc[128];
uniform vec2 d3d_half;   // 1 / Breite, 1 / Höhe des Viewports: halbes Pixel in Clip-Einheiten
vec4 d3d_clip(vec4 c) {
    c.z = 2.0 * c.z - c.w;
    c.y = -c.y;
    c.xy += d3d_half * c.w;
    return c;
}
// Zeilenvektor mal 4x4-Matrix, die ab Register base spaltenweise liegt (wie fxc float4x4 ablegt, dp4 je Register).
vec4 mul4(vec4 v, int base) {
    return vec4(dot(v, vc[base]), dot(v, vc[base + 1]), dot(v, vc[base + 2]), dot(v, vc[base + 3]));
}
// Quadratisches Lichtpolynom wie light_poly in shaders/common.hlsli: k[0..9] ab Register base.
vec4 light_poly(int base, vec3 d) {
    vec3 squares = d * d;
    vec3 products = vec3(d.x * d.y, d.z * d.x, d.y * d.z);
    vec4 sum = vc[base];
    sum += vc[base + 1] * squares.x;
    sum += vc[base + 2] * squares.y;
    sum += vc[base + 3] * squares.z;
    sum += vc[base + 4] * products.x;
    sum += vc[base + 5] * products.y;
    sum += vc[base + 6] * products.z;
    sum += vc[base + 7] * d.x;
    sum += vc[base + 8] * d.y;
    sum += vc[base + 9] * d.z;
    return sum;
}
layout(location = 0) in vec4 a_position;
layout(location = 1) in vec4 a_blendweight;
layout(location = 2) in vec4 a_blendindices;
layout(location = 3) in vec4 a_normal;
layout(location = 4) in vec4 a_color0;
layout(location = 5) in vec4 a_color1;
layout(location = 6) in vec4 a_texcoord0;
layout(location = 7) in vec4 a_texcoord1;
layout(location = 8) in vec4 a_texcoord2;
layout(location = 9) in vec4 a_texcoord3;
)GLSL";
}

// Gemeinsam für jeden Pixelshader: Konstantenfeld und Alphatest (Direct3D prüft ihn nach dem Shader).
std::string fragment_prelude() {
    return R"GLSL(
uniform vec4 pc[16];
uniform ivec2 d3d_alpha_test;   // x: D3DCMPFUNC, 0 = aus; y: Referenzwert 0..255
out vec4 d3d_frag;
void d3d_out(vec4 c) {
    c = clamp(c, 0.0, 1.0);
    if (d3d_alpha_test.x != 0) {
        int a = int(c.a * 255.0 + 0.5);
        int r = d3d_alpha_test.y;
        bool pass = true;
        switch (d3d_alpha_test.x) {
            case 1: pass = false; break;
            case 2: pass = a < r; break;
            case 3: pass = a == r; break;
            case 4: pass = a <= r; break;
            case 5: pass = a > r; break;
            case 6: pass = a != r; break;
            case 7: pass = a >= r; break;
            default: break;
        }
        if (!pass) discard;
    }
    d3d_frag = c;
}
)GLSL";
}

const char* const kFixedVertexShader = R"GLSL(
uniform mat4 u_wvp;       // Welt * Ansicht * Projektion in Direct3D-Reihenfolge, Speicher unverändert
uniform mat4 u_world;
uniform int u_rhw;        // 1: Position schon in Bildschirmpixeln (D3DFVF_XYZRHW)
uniform vec4 u_viewport;  // x, y, Breite, Höhe des Viewports
uniform int u_lighting;
uniform vec4 u_global_ambient;
uniform vec4 u_mat_diffuse;
uniform vec4 u_mat_ambient;
uniform vec4 u_mat_emissive;
uniform int u_diffuse_src;   // 0 Material, 1 Vertexfarbe
uniform int u_ambient_src;
uniform int u_light_on;
uniform vec3 u_light_dir;
uniform vec4 u_light_diffuse;
uniform vec4 u_light_ambient;
out vec4 v_col;
out vec4 v_uv;
void main() {
    vec4 col = a_color0;
    vec4 pos;
    if (u_rhw != 0) {
        // Bildschirmposition: Pixel i hat seine Mitte bei ganzer Koordinate (Direct3D 9), in OpenGL bei i + 0,5.
        float w = 1.0 / a_position.w;
        vec2 ndc = (a_position.xy + 0.5 - u_viewport.xy) / u_viewport.zw * 2.0 - 1.0;
        pos = vec4(ndc * w, (a_position.z * 2.0 - 1.0) * w, w);
    } else {
        pos = d3d_clip(u_wvp * vec4(a_position.xyz, 1.0));
    }
    if (u_lighting != 0) {
        vec3 n = normalize(mat3(u_world) * a_normal.xyz);
        vec4 dif = u_diffuse_src == 0 ? u_mat_diffuse : col;
        vec4 amb = u_ambient_src == 0 ? u_mat_ambient : col;
        vec3 c = u_global_ambient.rgb * amb.rgb + u_mat_emissive.rgb;
        if (u_light_on != 0) {
            float d = max(dot(n, -u_light_dir), 0.0);
            c += u_light_ambient.rgb * amb.rgb + d * u_light_diffuse.rgb * dif.rgb;
        }
        col = vec4(clamp(c, 0.0, 1.0), dif.a);
    }
    v_col = col;
    v_uv = a_texcoord0;
    gl_Position = pos;
}
)GLSL";

const char* const kFixedFragmentShader = R"GLSL(
uniform sampler2D s0;
uniform int u_has_tex;
uniform ivec3 u_color;   // Operation, Argument 1, Argument 2 der Texturstufe 0
uniform ivec3 u_alpha;
in vec4 v_col;
in vec4 v_uv;

vec4 pick(int arg, vec4 tex, vec4 dif) {
    return arg == 2 ? tex : dif;   // D3DTA_TEXTURE, sonst Diffuse/Current (Stufe 0: gleich)
}
vec4 combine(int op, vec4 a1, vec4 a2) {
    if (op == 2) return a1;                          // SELECTARG1
    if (op == 3) return a2;                          // SELECTARG2
    if (op == 4) return a1 * a2;                     // MODULATE
    if (op == 5) return clamp(a1 * a2 * 2.0, 0.0, 1.0);  // MODULATE2X
    return a2;
}
void main() {
    vec4 tex = u_has_tex != 0 ? texture(s0, v_uv.xy) : vec4(1.0);
    vec4 dif = v_col;
    vec4 c = dif;
    if (u_color.x != 1) {
        c.rgb = combine(u_color.x, pick(u_color.y, tex, dif), pick(u_color.z, tex, dif)).rgb;
        if (u_alpha.x != 1) c.a = combine(u_alpha.x, pick(u_alpha.y, tex, dif), pick(u_alpha.z, tex, dif)).a;
    }
    d3d_out(c);
}
)GLSL";

}  // namespace nfsu::d3dgl
