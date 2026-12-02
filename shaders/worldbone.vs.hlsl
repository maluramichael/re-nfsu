// Stadt, Figuren mit Knochen (Zuschauer, Fahnenmädchen; Mesh-Flag 0x01, Tabelle 0x701440 -> Platz 4),
// Vertexteil, nachgebildet nach fx/worldbone.efx (dort vs_1_1).
// Vertex 60 Byte: Position, Normale, Farbe, UV, drei Gewichte, drei Knochenindizes (als float).
// Register: c4 Auge im Objektraum, c5..c14 Lichtpolynom, c15/c16 Grundfarbe tief/Zuwachs, ab c17 16 Knochen
// zu je 4 Registern.
#include "common.hlsli"

float4 EyeInObject : register(c4);
float4 LightPoly[10] : register(c5);
float4 BaseLow : register(c15);
float4 BaseSpan : register(c16);
float4x4 Bone[16] : register(c17);

struct SkinVertex {
    float4 pos : POSITION;
    float4 nrm : NORMAL;
    float4 unused : COLOR0;
    float4 uv : TEXCOORD0;
    float4 w : BLENDWEIGHT;
    float4 bone : BLENDINDICES;
};

struct Lit {
    float4 clip : POSITION;
    float4 rgba : COLOR0;
    float4 uv : TEXCOORD0;
};

// Drei Knochen gewichtet aufsummiert.
float4 skin_position(SkinVertex v) {
    float4 sum = mul(v.pos, Bone[v.bone.x]) * v.w.x;
    sum += mul(v.pos, Bone[v.bone.y]) * v.w.y;
    sum += mul(v.pos, Bone[v.bone.z]) * v.w.z;
    return sum;
}

// Die Normale folgt nur dem ersten Knochen (ohne Verschiebung, Zeilen der Matrix einzeln gewichtet).
float3 skin_normal(SkinVertex v) {
    const float4x4 m = Bone[v.bone.x];
    float3 n = v.nrm.xxx * m[0].xyz;
    n += v.nrm.yyy * m[1].xyz;
    n += v.nrm.zzz * m[2].xyz;
    return n;
}

Lit main(SkinVertex v) {
    const float4 p = skin_position(v);
    const float3 n = skin_normal(v);

    float3 toEye = EyeInObject.xyz - p.xyz;
    toEye *= rsqrt(dot(toEye, toEye));
    const float4 blend = BaseLow + dot(toEye, n) * BaseSpan;

    float4 light = light_poly(LightPoly, n) * blend;
    light.w = blend.w;

    Lit r;
    r.clip = mul(p, ObjToClip);
    r.rgba = light;
    r.uv = v.uv;
    return r;
}
