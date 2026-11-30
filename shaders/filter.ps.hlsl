// Nachbau von pixel_shader4 aus fx/filter.efx: Summe von vier Abgriffen, je mit FilterWeights[i] gewichtet.
// Die .efx hat pixel_shader1..4 für 1..4 Abgriffe (Pass p0..p3); das Spiel setzt bei weniger Abgriffen die
// übrigen Gewichte auf 0 (0x40d090, 0x40d370, 0x40d6e0), deshalb rechnet hier immer die Fassung mit vier.
// Sampler wie filter_sampler0..3: CLAMP, LINEAR (setzt fx/post_process).
float4 FilterWeights[4] : register(c0);
sampler filter0 : register(s0);
sampler filter1 : register(s1);
sampler filter2 : register(s2);
sampler filter3 : register(s3);

float4 main(float2 t0 : TEXCOORD0, float2 t1 : TEXCOORD1, float2 t2 : TEXCOORD2, float2 t3 : TEXCOORD3) : COLOR0 {
    return tex2D(filter0, t0) * FilterWeights[0] + tex2D(filter1, t1) * FilterWeights[1] +
           tex2D(filter2, t2) * FilterWeights[2] + tex2D(filter3, t3) * FilterWeights[3];
}
