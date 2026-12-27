// Enhanced look: what of the scene glows, at half its size. Four taps between the pixels average 4 x 4 of them.
float4 Threshold : register(c0);  // red: from this brightness on a pixel glows
sampler scene0 : register(s0);
sampler scene1 : register(s1);
sampler scene2 : register(s2);
sampler scene3 : register(s3);

float4 main(float2 tap[4] : TEXCOORD0) : COLOR0 {
    const float3 sum = tex2D(scene0, tap[0]).rgb + tex2D(scene1, tap[1]).rgb + tex2D(scene2, tap[2]).rgb +
                       tex2D(scene3, tap[3]).rgb;
    const float3 colour = clamp(sum * 0.25, 0.0, 8.0);
    const float level = max(max(colour.r, colour.g), colour.b);
    return float4(colour * (max(level - Threshold.r, 0.0) / max(level, 0.001)), 1.0);
}
