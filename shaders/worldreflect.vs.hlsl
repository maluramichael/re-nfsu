// Nachbau von fx/worldreflect.efx, Technik "world" (vs_1_1), als vs_2_0.
// t1 ist die Bildschirmposition des Punkts für die Spiegeltextur (320 x 240, gleiche Kamera, SceneRTCreate
// 0x40a890): y gespiegelt, (xy + w) * 0.5, projektiv gelesen. Keine UV-Verschiebung (t0 = texcoord).
#include "common.hlsli"

struct VsIn {
    float4 position : POSITION;
    float4 color : COLOR0;
    float4 texcoord : TEXCOORD0;
};

struct VsOut {
    float4 position : POSITION;
    float4 color : COLOR0;
    float4 t0 : TEXCOORD0;
    float4 t1 : TEXCOORD1;
};

VsOut main(VsIn i) {
    VsOut o;
    float4 p = mul(i.position, WorldViewProj);
    o.position = p;
    o.t0 = i.texcoord;
    o.color = i.color;
    p.y = -p.y;
    p.xy += p.w;
    p.xy *= 0.5;
    o.t1 = p;
    return o;
}
