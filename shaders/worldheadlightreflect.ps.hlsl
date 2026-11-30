// Nachbau von fx/worldheadlightreflect.efx, Technik "world" (ps_1_1), als ps_2_0:
//   Farbe = (Kegel * Rampe * HeadlightColor + Vertexfarbe) * Textur * 2 + Texturalpha * Vertexalpha * Spiegelung,
//   Alpha = 1.
// c0 HeadlightColor. s0 diffusemap, s1 HEADLIGHTS, s2 Rampe, s3 ReflectedTex.
float4 HeadlightColor : register(c0);
sampler diffuse : register(s0);
sampler headlight : register(s1);
sampler headlight_clip : register(s2);
sampler reflected : register(s3);

float4 main(float4 color : COLOR0, float4 t0 : TEXCOORD0, float4 t1 : TEXCOORD1, float4 t2 : TEXCOORD2,
            float4 t3 : TEXCOORD3) : COLOR0 {
    float4 tex = tex2D(diffuse, t0.xy);
    float4 h = tex2Dproj(headlight, t1);
    float4 clip = tex1D(headlight_clip, t2.x);
    float4 r = tex2Dproj(reflected, t3);
    float3 diffuse_part = (h.rgb * clip.rgb * HeadlightColor.rgb + color.rgb) * tex.rgb;
    float3 reflect_part = tex.a * color.a * r.rgb;
    return float4(diffuse_part * 2 + reflect_part, 1.0);
}
