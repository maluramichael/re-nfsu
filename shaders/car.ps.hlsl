// Autolack, Pixelteil (Gegenstück zu car.vs.hlsl, nachgebildet nach fx/car.efx, dort ps_1_1).
//   Ergebnis = 2 * Textur * Grundfarbe; rgb dazu 2 * Texturalpha * (Glanz + 2 * Umgebung)
// Das Texturalpha ist die Glanzmaske (Lackhaut mit GLOSS-Maske, CompositeSkin 0x5a9ce0).
sampler paint : register(s0);         // WRAP, LINEAR
samplerCUBE surroundings : register(s1);  // CLAMP, LINEAR; Cubemap aus der Stadt (0x40b340)

float4 EnvLow : register(c0);
float4 EnvSpan : register(c1);

// Targets with more than 8 bits per channel (enhanced look) do not cut the alpha off at 1 before they blend.
float4 main(float4 base : COLOR0, float4 gloss : COLOR1, float4 reflDir : TEXCOORD0, float4 uv : TEXCOORD1) : COLOR0 {
    const float4 surface = tex2D(paint, uv.xy) * base;
    const float3 env = texCUBE(surroundings, reflDir.xyz).xyz * (2.0f * (EnvLow.xyz + gloss.w * EnvSpan.xyz));

    float4 result = 2.0f * surface;
    result.xyz += 2.0f * surface.w * (gloss.xyz + 2.0f * env);
    return float4(result.rgb, saturate(result.a));
}
