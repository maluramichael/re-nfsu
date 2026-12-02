// Nasse Straße ohne Scheinwerfer, Pixelteil:
//   rgb = Texel * Eckenfarbe * 2 + Eckenalpha * Texelalpha * Spiegelbild,  a = 1
// Wie nass eine Stelle ist, bestimmen also Ecken- und Texelalpha. Das Spiel liest das Spiegelbild in ps_1_1
// projektiv über TextureTransformFlags; ps_2_0 kennt das Flag nicht, deshalb tex2Dproj.
// s0 Fläche (WRAP), s1 Spiegelbild (WRAP wie im Effekt des Spiels).
sampler surface : register(s0);
sampler mirrorMap : register(s1);

float4 main(float4 rgba : COLOR0, float4 uv : TEXCOORD0, float4 mirrorUv : TEXCOORD1) : COLOR0 {
    const float4 texel = tex2D(surface, uv.xy);
    const float3 wetness = rgba.a * texel.a * tex2Dproj(mirrorMap, mirrorUv).rgb;
    return float4(texel.rgb * rgba.rgb * 2.0 + wetness, 1.0);
}
