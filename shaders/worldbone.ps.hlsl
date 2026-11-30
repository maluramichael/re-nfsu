// Nachbau von fx/worldbone.efx, Technik "world" (ps_1_1), als ps_2_0:
//   Farbe = Licht * Textur * 2, Alpha = Texturalpha * Lichtalpha * 2.
sampler diffuse : register(s0);

float4 main(float4 color : COLOR0, float4 t0 : TEXCOORD0) : COLOR0 {
    float4 tex = tex2D(diffuse, t0.xy);
    return float4(color.rgb * tex.rgb * 2, tex.a * color.a * 2);
}
