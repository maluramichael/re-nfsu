// Nasse Straße ohne Scheinwerfer, Vertexteil (nachgebildet nach fx/worldreflect.efx, dort vs_1_1).
// Zusätzlich zur UV die Bildschirmposition des Punkts für das Spiegelbild (320 x 240, gleiche Kamera,
// SceneRTCreate 0x40a890), siehe screen_uv in common.hlsli. Ohne UV-Verschiebung.
#include "common.hlsli"

struct CityVertex {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

struct Wet {
    float4 clip : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
    float4 mirrorUv : TEXCOORD1;
};

Wet main(CityVertex v) {
    Wet r;
    r.clip = mul(v.pos, ObjToClip);
    r.rgba = v.rgba;
    r.uv = v.uv;
    r.mirrorUv = screen_uv(r.clip);
    return r;
}
