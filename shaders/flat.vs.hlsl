// Einfachster Shader als Probe der Kette fxc -> Bytecode-Header -> gfx/shader.h:
// Position mal WorldViewProj, Vertexfarbe und UV durchreichen.
#include "common.hlsli"

struct VsIn {
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

struct VsOut {
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

VsOut main(VsIn i) {
    VsOut o;
    o.position = mul(i.position, WorldViewProj);
    o.color = i.color;
    o.uv = i.uv;
    return o;
}
