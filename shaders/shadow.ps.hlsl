// Pixel part of shadow.vs.hlsl: texel times vertex colour times 2, alpha too.
sampler image : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return tex2D(image, uv) * rgba * 2;
}
