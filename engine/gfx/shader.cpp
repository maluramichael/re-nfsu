#ifdef _WIN32
#include "gfx/shader.h"

#include <stdexcept>

namespace nfsu {

ShaderProgram::ShaderProgram(IDirect3DDevice9* device, const BYTE* vs_bytecode, const BYTE* ps_bytecode) {
    if (vs_bytecode && FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(vs_bytecode), vs_.put())))
        throw std::runtime_error("CreateVertexShader fehlgeschlagen (Shader Model 2 vorhanden?)");
    if (ps_bytecode && FAILED(device->CreatePixelShader(reinterpret_cast<const DWORD*>(ps_bytecode), ps_.put())))
        throw std::runtime_error("CreatePixelShader fehlgeschlagen (Shader Model 2 vorhanden?)");
}

void ShaderProgram::bind(IDirect3DDevice9* device) const {
    device->SetVertexShader(vs_.get());
    device->SetPixelShader(ps_.get());
}

void set_vs_matrix(IDirect3DDevice9* device, UINT reg, const Mat4& m) {
    float t[16];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) t[r * 4 + c] = m.m[c][r];
    device->SetVertexShaderConstantF(reg, t, 4);
}

void set_vs_vector(IDirect3DDevice9* device, UINT reg, float x, float y, float z, float w) {
    const float v[4] = {x, y, z, w};
    device->SetVertexShaderConstantF(reg, v, 1);
}

void set_ps_vector(IDirect3DDevice9* device, UINT reg, float x, float y, float z, float w) {
    const float v[4] = {x, y, z, w};
    device->SetPixelShaderConstantF(reg, v, 1);
}

void unbind_shaders(IDirect3DDevice9* device) {
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
}

}  // namespace nfsu
#endif
