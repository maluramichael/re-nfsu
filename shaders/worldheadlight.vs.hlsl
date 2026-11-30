// Nachbau von fx/worldheadlight.efx, Technik "world" (vs_1_1), als vs_2_0.
// c4 TextureOffset, c5..c8 HeadlightWVP (Effect_SetObjectParams 0x4100a0: Welt * VP(Ansicht 8) * T(0.5, 0.5, 0)).
// t2.x liest die Rampe 0x40e560 bei w * 0.005 + 0.5 (w = Tiefe vor dem Scheinwerfer).
#include "common.hlsli"

float4 TextureOffset : register(c4);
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
};

VsOut main(VsIn i) {
    VsOut o;
    o.position = mul(i.position, WorldViewProj);
    float4 tp = mul(i.position, HeadlightWVP);
    o.t0 = i.texcoord + TextureOffset;
    o.t1 = tp;
    o.t2 = float4(0.0, 0.0, 1.0, 1.0);
    o.t2.x = tp.w * 0.005 + 0.5;
    o.color = i.color;
    return o;
}
