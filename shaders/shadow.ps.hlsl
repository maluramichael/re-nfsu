// Pixel part of shadow.vs.hlsl: texel times vertex colour times 2, alpha too.
sampler image : register(s0);

// Targets with more than 8 bits per channel (enhanced look) do not cut the alpha off at 1 before they blend.
float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    const float4 c = tex2D(image, uv) * rgba * 2;
    return float4(c.rgb, saturate(c.a));
}
