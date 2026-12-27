// Enhanced look: distance from the headlights. The alpha is that of world.ps.hlsl, for fences and trees.
sampler surface : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0, float distance : TEXCOORD1) : COLOR0 {
    return float4(distance.xxx, saturate(tex2D(surface, uv).a * rgba.a * 2));
}
