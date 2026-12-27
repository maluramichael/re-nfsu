// Enhanced look: gloss and surroundings of car.vs.hlsl and car.ps.hlsl, worked out for every pixel. Highlights and reflections no
// longer follow the triangles, and highlights may be brighter than white.
#include "common.hlsli"

float4 EnvLow : register(c0);
float4 EnvSpan : register(c1);
float4 BaseLow : register(c2);
float4 BaseSpan : register(c3);
float4 GlossLow : register(c4);
float4 GlossSpan : register(c5);
float4 Exponents : register(c6);  // z: brightest value
float4x4 ObjToView : register(c7);
float4 LightPoly[10] : register(c11);

sampler paint : register(s0);
sampler surroundings : register(s1);

float4 main(float2 uv : TEXCOORD0, float3 normal : TEXCOORD1, float3 eye : TEXCOORD2,
            float3 light : TEXCOORD3) : COLOR0 {
    const float3 nrm = normalize(normal);
    const float3 toEye = normalize(eye);
    const float facing = max(0.01, dot(toEye, nrm));
    const float3 mirror = 2.0 * facing * nrm - toEye;

    const float4 baseBlend = BaseLow + facing * BaseSpan;
    const float4 surface = tex2D(paint, uv) * float4(max(light, 0.0) * baseBlend.rgb, baseBlend.a);

    const float4 atMirror = light_poly(LightPoly, mirror);
    const float3 glossBlend = GlossLow.rgb + pow(facing, Exponents.x) * GlossSpan.rgb;
    const float3 gloss = max(atMirror.rgb, 0.0) * pow(saturate(atMirror.a), Exponents.x) * glossBlend;

    const float3 env = texCUBE(surroundings, mul(mirror, (float3x3)ObjToView)).rgb *
                       (EnvLow.rgb + pow(facing, Exponents.y) * EnvSpan.rgb);
    const float3 lit = surface.rgb + surface.a * (0.5 * gloss + 4.0 * env);
    return float4(min(lit, Exponents.z), saturate(surface.a));
}
