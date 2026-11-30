// Nachbau von fx/worldbone.efx, Technik "world" (vs_1_1), als vs_2_0. Zuschauer und Fahnenmädchen (Mesh-Flag 0x01,
// Tabelle 0x701440 -> Platz 4). Vertex 60 Byte: Position, Normale, Farbe, UV, 3 Gewichte, 3 Knochenindizes (float).
// Konstanten: c0..c3 WorldViewProj, c4 LocalEyePos (Auge im Objektraum), c5..c14 HarmonicCoeff[10],
// c15 DiffuseMin, c16 DiffuseRange, c17.. BlendMatrices[16] (je 4 Register).
#include "common.hlsli"

float4 LocalEyePos : register(c4);
float4 HarmonicCoeff[10] : register(c5);
float4 DiffuseMin : register(c15);
float4 DiffuseRange : register(c16);
float4x4 BlendMatrices[16] : register(c17);

struct VsIn {
    float4 position : POSITION;
    float4 normal : NORMAL;
    float4 color : COLOR0;
    float4 texcoord : TEXCOORD0;
    float4 weight : BLENDWEIGHT;
    float4 index : BLENDINDICES;
};

struct VsOut {
    float4 position : POSITION;
    float4 color : COLOR0;
    float4 t0 : TEXCOORD0;
};

VsOut main(VsIn i) {
    VsOut o;
    float4 p = mul(i.position, BlendMatrices[i.index.x]) * i.weight.x;
    p += mul(i.position, BlendMatrices[i.index.y]) * i.weight.y;
    p += mul(i.position, BlendMatrices[i.index.z]) * i.weight.z;

    // Normale nur mit der ersten Matrix (wie in der .efx, transponiert gerechnet).
    float3 n = i.normal.xxx * BlendMatrices[i.index.x][0].xyz;
    n += i.normal.yyy * BlendMatrices[i.index.x][1].xyz;
    n += i.normal.zzz * BlendMatrices[i.index.x][2].xyz;

    float3 view_vector = LocalEyePos.xyz - p.xyz;
    view_vector *= rsqrt(dot(view_vector, view_vector));
    float vdotn = dot(view_vector, n);
    float4 diffuse_scale = DiffuseMin + vdotn * DiffuseRange;

    float3 sq = n * n;
    float3 cr = float3(n.x * n.y, n.z * n.x, n.y * n.z);
    float4 c = HarmonicCoeff[0];
    c += HarmonicCoeff[1] * sq.x;
    c += HarmonicCoeff[2] * sq.y;
    c += HarmonicCoeff[3] * sq.z;
    c += HarmonicCoeff[4] * cr.x;
    c += HarmonicCoeff[5] * cr.y;
    c += HarmonicCoeff[6] * cr.z;
    c += HarmonicCoeff[7] * n.x;
    c += HarmonicCoeff[8] * n.y;
    c += HarmonicCoeff[9] * n.z;
    c *= diffuse_scale;
    c.w = diffuse_scale.w;
    o.color = c;

    o.position = mul(p, WorldViewProj);
    o.t0 = i.texcoord;
    return o;
}
