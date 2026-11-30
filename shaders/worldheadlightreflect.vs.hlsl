// Nachbau von fx/worldheadlightreflect.efx, Technik "world" (vs_1_1), als vs_2_0.
// c5..c8 HeadlightWVP. Keine UV-Verschiebung (t0 = texcoord). t3 = Bildschirmposition für die Spiegeltextur.
#include "common.hlsli"

float4x4 HeadlightWVP : register(c5);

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
    float4 t2 : TEXCOORD2;
    float4 t3 : TEXCOORD3;
};

VsOut main(VsIn i) {
    VsOut o;
    float4 p = mul(i.position, WorldViewProj);
    o.position = p;
    float4 tp = mul(i.position, HeadlightWVP);
    o.t0 = i.texcoord;
    o.t1 = tp;
    o.t2 = float4(0.0, 0.0, 1.0, 1.0);
    o.t2.x = tp.w * 0.005 + 0.5;
    p.y = -p.y;
    p.xy += p.w;
    p.xy *= 0.5;
    o.t3 = p;
    o.color = i.color;
    return o;
}
