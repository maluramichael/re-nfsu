// Nachbau von fx/world.efx, Technik "world" (vs_1_1), als vs_2_0.
// Konstanten: c0..c3 WorldViewProj (common.hlsli), c4 TextureOffset (UV-Verschiebung, RenderQueue_BindMaterial
// 0x40f3d0 setzt sie je Textur über den Effektparameter +0xd0).
#include "common.hlsli"

float4 TextureOffset : register(c4);

struct VsIn {
    float4 position : POSITION;
    float4 color : COLOR0;
    float4 texcoord : TEXCOORD0;
};

struct VsOut {
    float4 position : POSITION;
    float4 color : COLOR0;
    float4 tex : TEXCOORD0;
};

VsOut main(VsIn i) {
    VsOut o;
    o.position = mul(i.position, WorldViewProj);
    o.tex = i.texcoord + TextureOffset;
    o.color = i.color;
    return o;
}
