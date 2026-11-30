// Bildfilter, Pixelteil: gewichtete Summe aus vier Abgriffen (c0..c3 je ein Gewicht als float4).
// Das Spiel hat Fassungen für ein bis vier Abgriffe; bei weniger Abgriffen setzt es die übrigen Gewichte auf 0
// (0x40d090, 0x40d370, 0x40d6e0), deshalb genügt hier die Fassung mit vier. Sampler CLAMP, LINEAR
// (setzt engine/fx/post_process).
float4 TapWeight[4] : register(c0);
sampler source0 : register(s0);
sampler source1 : register(s1);
sampler source2 : register(s2);
sampler source3 : register(s3);

float4 main(float2 tap[4] : TEXCOORD0) : COLOR0 {
    float4 acc = tex2D(source0, tap[0]) * TapWeight[0];
    acc += tex2D(source1, tap[1]) * TapWeight[1];
    acc += tex2D(source2, tap[2]) * TapWeight[2];
    acc += tex2D(source3, tap[3]) * TapWeight[3];
    return acc;
}
