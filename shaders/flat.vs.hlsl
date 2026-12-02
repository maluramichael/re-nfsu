// Einfachster Shader, auch Probe der Kette fxc -> Bytecode-Header -> gfx/shader.h:
// Ecke in den Clipraum, Farbe und UV unverändert weiter.
#include "common.hlsli"

struct FlatVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float2 uv : TEXCOORD0;
};

FlatVertex main(FlatVertex v) {
    FlatVertex r = v;
    r.pos = mul(v.pos, ObjToClip);
    return r;
}
