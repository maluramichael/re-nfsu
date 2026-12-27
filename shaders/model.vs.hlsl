// A mesh with the light baked into its vertex colours, without an effect of its own (engine/gfx/model.cpp). What the
// fixed function did for it: position by the matrix, colour and UV passed on, UV moved by c4.
#include "common.hlsli"

float4 UvShift : register(c4);

struct MeshVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

MeshVertex main(MeshVertex v) {
    MeshVertex r;
    r.pos = mul(v.pos, ObjToClip);
    r.rgba = v.rgba;
    r.uv = v.uv + UvShift;
    return r;
}
