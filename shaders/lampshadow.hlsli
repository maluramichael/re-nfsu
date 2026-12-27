// Enhanced look: how much of the headlights reaches a point (engine/gfx/lamp_shadow.h).
#define LAMP_MAP_SIZE 2048.0

float lit_at(sampler distances, float2 texel, float limit) {
    return tex2D(distances, texel / LAMP_MAP_SIZE).r >= limit ? 1.0 : 0.0;
}

// cone: position in the beam, projective, w in metres.
float lamp_light(sampler distances, float4 cone) {
    const float2 at = cone.xy / cone.w * LAMP_MAP_SIZE;
    const float2 part = frac(at);
    const float2 texel = at - part + 0.5;
    // The lamp stands 0.75 m above the road, so one texel of road covers more and more metres with the distance.
    const float far = cone.w * 0.01;
    const float limit = far - 0.0025 - 0.1 * far * far;
    const float2 top = float2(lit_at(distances, texel, limit), lit_at(distances, texel + float2(1, 0), limit));
    const float2 low = float2(lit_at(distances, texel + float2(0, 1), limit), lit_at(distances, texel + float2(1, 1), limit));
    const float2 rows = lerp(float2(top.x, low.x), float2(top.y, low.y), part.x);
    return lerp(rows.x, rows.y, part.y);
}
