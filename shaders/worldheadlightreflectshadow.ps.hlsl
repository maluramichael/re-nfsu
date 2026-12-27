// Enhanced look: worldheadlightreflect.ps.hlsl with what stands in the beam in front.
#include "lampshadow.hlsli"

float4 LampColor : register(c0);
sampler surface : register(s0);
sampler coneMap : register(s1);
sampler rampMap : register(s2);
sampler mirrorMap : register(s3);
sampler distances : register(s4);

float4 main(float4 rgba : COLOR0, float4 uv : TEXCOORD0, float4 cone : TEXCOORD1, float4 ramp : TEXCOORD2,
            float4 mirrorUv : TEXCOORD3) : COLOR0 {
    const float4 texel = tex2D(surface, uv.xy);
    const float3 beam = tex2Dproj(coneMap, cone).rgb * tex1D(rampMap, ramp.x).rgb * LampColor.rgb *
                        lamp_light(distances, cone);
    const float3 wetness = texel.a * rgba.a * tex2Dproj(mirrorMap, mirrorUv).rgb;
    return float4((beam + rgba.rgb) * texel.rgb * 2 + wetness, 1.0);
}
