// Shadow under a car (engine/scene/car_model.cpp): position by the matrix, colour and UV passed on.
#include "common.hlsli"

struct ShadowVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float2 uv : TEXCOORD0;
};

ShadowVertex main(ShadowVertex v) {
    ShadowVertex r = v;
    r.pos = mul(v.pos, ObjToClip);
    return r;
}
