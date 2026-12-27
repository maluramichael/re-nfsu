// Pixel part of model.vs.hlsl, texel times vertex colour (D3DTOP_MODULATE).
sampler image : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return tex2D(image, uv) * rgba;
}
