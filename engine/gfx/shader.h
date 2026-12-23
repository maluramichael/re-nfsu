#pragma once
#ifdef _WIN32
#include <d3d9.h>

#include "core/math.h"
#include "gfx/com_ptr.h"

namespace nfsu {

// Vertex- und Pixelshader aus eingebettetem Bytecode (shaders/*.hlsl, beim Bauen mit fxc übersetzt).
// Verwendung:
//   #include "shaders/flat_vs.h"
//   #include "shaders/flat_ps.h"
//   ShaderProgram flat(device, g_flat_vs, g_flat_ps);
//   flat.bind(device);
//   set_vs_matrix(device, 0, world * view * proj);   // c0..c3 = WorldViewProj (shaders/common.hlsli)
class ShaderProgram {
public:
    ShaderProgram(IDirect3DDevice9* device, const BYTE* vs_bytecode, const BYTE* ps_bytecode);

    void bind(IDirect3DDevice9* device) const;

private:
    ComPtr<IDirect3DVertexShader9> vs_;
    ComPtr<IDirect3DPixelShader9> ps_;
};

// Setzt eine Matrix in vier Vertexshader-Register ab reg, transponiert für mul(pos, m) in HLSL
// (fxc legt float4x4 spaltenweise ab).
void set_vs_matrix(IDirect3DDevice9* device, UINT reg, const Mat4& m);
void set_vs_vector(IDirect3DDevice9* device, UINT reg, float x, float y, float z, float w);
void set_ps_vector(IDirect3DDevice9* device, UINT reg, float x, float y, float z, float w);

// Löst die Shader wieder vom Gerät (zurück zur festen Pipeline).
void unbind_shaders(IDirect3DDevice9* device);

}  // namespace nfsu
#endif
