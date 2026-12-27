// Pixel part of model.vs.hlsl, colour doubled (D3DTOP_MODULATE2X), alpha not.
sampler image : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    const float4 c = tex2D(image, uv) * rgba;
    return float4(c.rgb * 2, c.a);
}
