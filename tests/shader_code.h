#pragma once
// Prüft eingebettete Shader je Plattform: Windows trägt Direct3D-9-Bytecode (fxc, Versions-Token vs_2_0/ps_2_0),
// macOS den GLSL-Text aus shaders/gl/ (nullterminiert, enthält main).
#include <cstring>

#include "platform/os.h"

namespace nfsu::test {

#if NFSU_D3D9
inline bool is_vertex_shader(const BYTE* code) {
    DWORD token = 0;
    std::memcpy(&token, code, 4);
    return token == 0xFFFE0200u;  // vs_2_0
}
inline bool is_pixel_shader(const BYTE* code) {
    DWORD token = 0;
    std::memcpy(&token, code, 4);
    return token == 0xFFFF0200u;  // ps_2_0
}
#else
inline bool has_main(const BYTE* code) {
    return std::strstr(reinterpret_cast<const char*>(code), "void main()") != nullptr;
}
inline bool is_vertex_shader(const BYTE* code) {
    return has_main(code) && std::strstr(reinterpret_cast<const char*>(code), "gl_Position") != nullptr;
}
inline bool is_pixel_shader(const BYTE* code) {
    return has_main(code) && std::strstr(reinterpret_cast<const char*>(code), "render_out(") != nullptr;
}
#endif

}  // namespace nfsu::test
