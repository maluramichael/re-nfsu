#pragma once
// Checks an embedded shader: the GLSL text (zero terminated, with main) and on Windows the Direct3D 9 bytecode with its
// version token. A vertex shader may have no bytecode (render::ShaderCode).
#include <cstring>

#include "render/types.h"

namespace nfsu::test {

inline bool has_text(const render::ShaderCode& code, const char* needed) {
    return code.glsl && std::strstr(code.glsl, "void main()") && std::strstr(code.glsl, needed);
}
inline bool has_token(const render::ShaderCode& code, uint32_t token) {
#ifdef _WIN32
    return code.d3d9 && std::memcmp(code.d3d9, &token, sizeof(token)) == 0;
#else
    return token != 0 && !code.d3d9;
#endif
}
inline bool is_vertex_shader(const render::ShaderCode& code) {
    return has_text(code, "gl_Position") && has_token(code, 0xFFFE0200u);  // vs_2_0
}
inline bool is_pixel_shader(const render::ShaderCode& code) {
    return has_text(code, "render_out(") && has_token(code, 0xFFFF0200u);  // ps_2_0
}

}  // namespace nfsu::test
