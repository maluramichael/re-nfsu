// Stadt im Scheinwerferkegel des Spielerautos, Vertexteil (nachgebildet nach fx/worldheadlight.efx, dort vs_1_1).
// c4: UV-Verschiebung; c5..c8: Objekt -> Scheinwerferprojektion (Effect_SetObjectParams 0x4100a0:
// Welt * Sicht/Projektion der Ansicht 8 * T(0.5, 0.5, 0)). Die Rampe 0x40e560 wird nach der Tiefe gelesen.
#include "common.hlsli"

float4 UvShift : register(c4);
float4x4 ObjToLamp : register(c5);

struct CityVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

struct Lamped {
    float4 clip : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
    float4 cone : TEXCOORD1;   // projektiv
    float4 ramp : TEXCOORD2;
};

Lamped main(CityVertex v) {
    const float4 lamp = mul(v.pos, ObjToLamp);
    Lamped r;
    r.clip = mul(v.pos, ObjToClip);
    r.rgba = v.rgba;
    r.uv = v.uv + UvShift;
    r.cone = lamp;
    r.ramp = ramp_coord(lamp.w);
    return r;
}
