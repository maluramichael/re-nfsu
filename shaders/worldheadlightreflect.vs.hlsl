// Nasse Straße im Scheinwerferkegel, Vertexteil (nachgebildet nach fx/worldheadlightreflect.efx, dort vs_1_1).
// c5..c8: Objekt -> Scheinwerferprojektion wie in worldheadlight.vs.hlsl. Ohne UV-Verschiebung; dazu die
// Bildschirmposition für die Spiegeltextur.
#include "common.hlsli"

float4x4 ObjToLamp : register(c5);

struct CityVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

struct WetLamped {
    float4 clip : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
    float4 cone : TEXCOORD1;
    float4 ramp : TEXCOORD2;
    float4 mirrorUv : TEXCOORD3;
};

WetLamped main(CityVertex v) {
    const float4 clip = mul(v.pos, ObjToClip);
    const float4 lamp = mul(v.pos, ObjToLamp);
    WetLamped r;
    r.clip = clip;
    r.rgba = v.rgba;
    r.uv = v.uv;
    r.cone = lamp;
    r.ramp = ramp_coord(lamp.w);
    r.mirrorUv = screen_uv(clip);
    return r;
}
