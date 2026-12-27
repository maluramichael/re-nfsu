// Coloured lines over the picture (app/wall_overlay.cpp).
#include "common.hlsli"

struct LineVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
};

LineVertex main(LineVertex v) {
    LineVertex r = v;
    r.pos = mul(v.pos, ObjToClip);
    return r;
}
