// Enhanced look: car.vs.hlsl with only the light that changes slowly over the paint. The rest is in carsmooth.ps.hlsl.
#include "common.hlsli"

float4 EyeInObject : register(c8);
float4 LightPoly[10] : register(c9);

struct Vertex {
    float4 pos : POSITION;
    float4 nrm : NORMAL;
    float4 uv : TEXCOORD0;
};

struct Interp {
    float4 clip : POSITION;
    float2 uv : TEXCOORD0;
    float3 nrm : TEXCOORD1;
    float3 toEye : TEXCOORD2;
    float3 light : TEXCOORD3;  // on a surface that faces this way
};

Interp main(Vertex v) {
    Interp r;
    r.clip = mul(v.pos, ObjToClip);
    r.uv = v.uv.xy;
    r.nrm = v.nrm.xyz;
    r.toEye = EyeInObject.xyz - v.pos.xyz;
    r.light = light_poly(LightPoly, v.nrm.xyz).rgb;
    return r;
}
