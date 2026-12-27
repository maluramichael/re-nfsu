// Stadt im Scheinwerferkegel, Pixelteil:
//   rgb = (Kegel * Rampe * Lichtfarbe + Eckenfarbe) * Texel * 2,  a = Texelalpha * Eckenalpha * 2
// c0: Lichtfarbe (0.8, 0.8, 0.9, 0) aus 0x7010ac. s0 Fläche, s1 Kegeltextur HEADLIGHTS (CLAMP), s2 Rampe 64 x 1
// (CLAMP). Der Kegel wird projektiv gelesen; die Rampenkoordinate hat w = 1, dort genügt tex1D.
float4 LampColor : register(c0);
sampler surface : register(s0);
sampler coneMap : register(s1);
sampler rampMap : register(s2);

// Targets with more than 8 bits per channel (enhanced look) do not cut the alpha off at 1 before they blend.
float4 main(float4 rgba : COLOR0, float4 uv : TEXCOORD0, float4 cone : TEXCOORD1, float4 ramp : TEXCOORD2) : COLOR0 {
    const float4 texel = tex2D(surface, uv.xy);
    const float4 beam = tex2Dproj(coneMap, cone) * tex1D(rampMap, ramp.x) * LampColor;
    const float4 lit = (beam + rgba) * texel * 2;
    return float4(lit.rgb, saturate(texel.a * rgba.a * 2));
}
