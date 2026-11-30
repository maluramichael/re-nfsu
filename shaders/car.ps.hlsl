// Pixelshader der Autos: Rechnung von fx/car.efx, Technik "car" (pixel_shader, im Spiel ps_1_1).
//   out = 2 * tex * diffuse;  out.rgb += 2 * tex.a * (specular + 2 * env)
// Das Texturalpha ist die Spiegelmaske (Lackhaut: GLOSS, CompositeSkin 0x5a9ce0).
sampler diffusemap : register(s0);    // WRAP, LINEAR (car.efx sampler samp)
samplerCUBE envmap : register(s1);    // CLAMP, LINEAR (car.efx envmap_sampler), Cubemap 0x40b340

float4 EnvmapMin : register(c0);
float4 EnvmapRange : register(c1);

struct PsIn {
    float4 diffuse_color : COLOR0;
    float4 specular_color : COLOR1;
    float4 t0 : TEXCOORD0;
    float4 t1 : TEXCOORD1;
};

float4 main(PsIn i) : COLOR0 {
    float4 diffuse_sample = tex2D(diffusemap, i.t1.xy);
    float4 envmap_sample = texCUBE(envmap, i.t0.xyz);

    float4 diffuse_color = diffuse_sample * i.diffuse_color;
    float3 specular_color = i.specular_color.xyz;
    float3 envmap_color = envmap_sample.xyz * (2.0f * (EnvmapMin.xyz + i.specular_color.w * EnvmapRange.xyz));

    float4 output = 2.0f * diffuse_color;
    output.xyz += 2.0f * diffuse_color.w * (specular_color + 2.0f * envmap_color);
    return output;
}
