// Partikel-Pixel wie im Welt-Effekt des Spiels: Texel mal Eckenfarbe mal 2, auch im Alpha. Deshalb halbiert das
// Spiel das Partikel-Alpha vor dem Schreiben (0x40463c), und 128 heißt in den Farbkurven "unverändert".
sampler sprite : register(s0);

// Targets with more than 8 bits per channel (enhanced look) do not cut the alpha off at 1 before they blend.
float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    const float4 c = tex2D(sprite, uv) * rgba * 2;
    return float4(c.rgb, saturate(c.a));
}
