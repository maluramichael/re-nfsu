// Enhanced look: the scene with its glow. A noise of less than one step of the screen's 8 bits hides the bands that
// dark skies and soft glows have otherwise.
float4 Strength : register(c0);  // red: of the glow, green: of the noise
sampler scene : register(s0);
sampler glow : register(s1);

float4 main(float2 tap[4] : TEXCOORD0) : COLOR0 {
    const float noise = frac(sin(dot(tap[0], float2(1129.898, 7823.3))) * 4375.85) - 0.5;
    const float3 lit = tex2D(scene, tap[0]).rgb + tex2D(glow, tap[1]).rgb * Strength.r;
    return float4(lit + noise * Strength.g, 1.0);
}
