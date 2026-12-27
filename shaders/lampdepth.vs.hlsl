// Enhanced look: what the headlights of the player's car see (engine/gfx/lamp_shadow.h).
#include "common.hlsli"

struct Vertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

struct Interp {
    float4 clip : POSITION;
    float4 rgba : COLOR0;
    float2 uv : TEXCOORD0;
    float distance : TEXCOORD1;
};

Interp main(Vertex v) {
    Interp r;
    r.clip = mul(v.pos, ObjToClip);
    r.rgba = v.rgba;
    r.uv = v.uv.xy;
    r.distance = r.clip.w * 0.01;  // the beam ends at 100 m
    return r;
}
