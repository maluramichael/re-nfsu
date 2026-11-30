// Stadt, einfache Flächen, Pixelteil: Texel mal Eckenfarbe, verdoppelt (Farbe und Alpha).
// s0: Flächentextur (WRAP, linear mit Mip).
sampler surface : register(s0);

float4 main(float4 rgba : COLOR0, float4 uv : TEXCOORD0) : COLOR0 {
    return tex2D(surface, uv.xy) * rgba * 2;
}
