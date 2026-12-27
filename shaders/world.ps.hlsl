// Stadt, einfache Flächen, Pixelteil: Texel mal Eckenfarbe, verdoppelt (Farbe und Alpha).
// s0: Flächentextur (WRAP, linear mit Mip).
sampler surface : register(s0);

// Targets with more than 8 bits per channel (enhanced look) do not cut the alpha off at 1 before they blend.
float4 main(float4 rgba : COLOR0, float4 uv : TEXCOORD0) : COLOR0 {
    const float4 c = tex2D(surface, uv.xy) * rgba * 2;
    return float4(c.rgb, saturate(c.a));
}
