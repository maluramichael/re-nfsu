// Gegenstück zu flat.vs.hlsl: Texel mal Eckenfarbe.
sampler image : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return rgba * tex2D(image, uv);
}
