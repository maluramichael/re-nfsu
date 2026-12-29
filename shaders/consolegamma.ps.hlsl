// Console gamma: every channel of the finished frame picks its new value from the table of engine/fx/console_gamma.h.
sampler frame : register(s0);
sampler curve : register(s1);  // 256 x 1

float4 main(float2 tap[4] : TEXCOORD0) : COLOR0 {
    const float3 at = tex2D(frame, tap[0]).rgb * (255.0 / 256.0) + 0.5 / 256.0;  // the middle of the texel
    return float4(tex2D(curve, float2(at.r, 0.5)).r, tex2D(curve, float2(at.g, 0.5)).g,
                  tex2D(curve, float2(at.b, 0.5)).b, 1.0);
}
