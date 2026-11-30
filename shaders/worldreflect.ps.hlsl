// Nachbau von fx/worldreflect.efx, Technik "world" (ps_1_1), als ps_2_0:
//   Farbe = Textur * Vertexfarbe * 2 + Vertexalpha * Texturalpha * Spiegelung, Alpha = 1.
// Wie nass eine Stelle ist, malen also Vertexalpha und Texturalpha. TextureTransformFlags[1] = Projected teilt in
// ps_1_1 durch w; ps_2_0 ignoriert das Flag, deshalb tex2Dproj.
// s0 = diffusemap (WRAP), s1 = ReflectedTex (WRAP laut sampler_state der .efx).
sampler diffuse : register(s0);
sampler reflected : register(s1);

float4 main(float4 color : COLOR0, float4 t0 : TEXCOORD0, float4 t1 : TEXCOORD1) : COLOR0 {
    float4 dc = tex2D(diffuse, t0.xy);
    float4 r = tex2Dproj(reflected, t1);
    float3 diffuse_part = dc.rgb * color.rgb;
    float3 reflect_part = color.a * dc.a * r.rgb;
    return float4(diffuse_part * 2.0 + reflect_part, 1.0);
}
