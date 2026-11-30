// Nachbau von fx/world.efx, Technik "world" (ps_1_1), als ps_2_0:
//   Farbe = Textur * Vertexfarbe * 2, Alpha = Texturalpha * Vertexalpha * 2.
// s0 = diffusemap (WRAP, linear mit Mip).
sampler diffuse : register(s0);

float4 main(float4 color : COLOR0, float4 tex : TEXCOORD0) : COLOR0 {
    float4 d = tex2D(diffuse, tex.xy) * color * 2;
    return d;
}
