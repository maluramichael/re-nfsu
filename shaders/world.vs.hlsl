// Stadt, einfache Flächen, Vertexteil (nachgebildet nach dem Welt-Effekt fx/world.efx, dort vs_1_1).
// c4: UV-Verschiebung je Textur (RenderQueue_BindMaterial 0x40f3d0 setzt sie über den Effektparameter +0xd0).
#include "common.hlsli"

float4 UvShift : register(c4);

struct CityVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

CityVertex main(CityVertex v) {
    CityVertex r;
    r.pos = mul(v.pos, ObjToClip);
    r.rgba = v.rgba;
    r.uv = v.uv + UvShift;
    return r;
}
