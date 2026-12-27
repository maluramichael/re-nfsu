// Figuren mit Knochen, Pixelteil: Licht mal Texel, verdoppelt; im Alpha ebenso.
sampler skin : register(s0);

// Targets with more than 8 bits per channel (enhanced look) do not cut the alpha off at 1 before they blend.
float4 main(float4 light : COLOR0, float4 uv : TEXCOORD0) : COLOR0 {
    const float4 texel = tex2D(skin, uv.xy);
    return float4(light.rgb * texel.rgb * 2, saturate(texel.a * light.a * 2));
}
