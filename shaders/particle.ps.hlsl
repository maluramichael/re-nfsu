// Partikel-Pixel wie im Welt-Effekt des Spiels: Texel mal Eckenfarbe mal 2, auch im Alpha. Deshalb halbiert das
// Spiel das Partikel-Alpha vor dem Schreiben (0x40463c), und 128 heißt in den Farbkurven "unverändert".
sampler sprite : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return tex2D(sprite, uv) * rgba * 2;
}
