// Nachbau von fx/worldheadlight.efx, Technik "world" (ps_1_1), als ps_2_0:
//   Farbe = (Kegel * Rampe * HeadlightColor + Vertexfarbe) * Textur * 2, Alpha = Texturalpha * Vertexalpha * 2.
// c0 HeadlightColor (0.8, 0.8, 0.9, 0) aus 0x7010ac. s0 diffusemap, s1 HEADLIGHTS (CLAMP), s2 Rampe 64 x 1 (CLAMP).
// Kegel projektiv (TextureTransformFlags[1] = Projected); t2 hat w = 1, dort reicht tex1D.
float4 HeadlightColor : register(c0);
sampler diffuse : register(s0);
sampler headlight : register(s1);
sampler headlight_clip : register(s2);

float4 main(float4 color : COLOR0, float4 t0 : TEXCOORD0, float4 t1 : TEXCOORD1, float4 t2 : TEXCOORD2) : COLOR0 {
    float4 tex = tex2D(diffuse, t0.xy);
    float4 h = tex2Dproj(headlight, t1);
    float4 clip = tex1D(headlight_clip, t2.x);
    float4 o = (h * clip * HeadlightColor + color) * tex * 2;
    return float4(o.rgb, tex.a * color.a * 2);
}
