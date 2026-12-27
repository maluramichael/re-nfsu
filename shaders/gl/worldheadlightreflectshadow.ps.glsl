// Native GLSL version of shaders/worldheadlightreflectshadow.ps.hlsl.
struct Placement {
    mat4 clip;
    mat4 lamp_clip;
};
layout(std140) uniform HeadlightTransform {
    vec4 uv_shift;
    vec4 light_color;
    Placement at[8];
} headlight;
uniform sampler2D s0;
uniform sampler2D s1;
uniform sampler2D s2;
uniform sampler2D s3;
uniform sampler2D s4;
in vec4 v_rgba;
in vec4 v_uv;
in vec4 v_cone;
in vec4 v_ramp;
in vec4 v_mirror_uv;

float lit_at(ivec2 texel, float limit) {
    ivec2 last = textureSize(s4, 0) - 1;
    return texelFetch(s4, clamp(texel, ivec2(0), last), 0).r >= limit ? 1.0 : 0.0;
}

// See lamp_light in shaders/lampshadow.hlsli.
float lamp_light() {
    vec2 at = v_cone.xy / v_cone.w * vec2(textureSize(s4, 0));
    vec2 part = fract(at);
    ivec2 texel = ivec2(floor(at));
    float far = v_cone.w * 0.01;
    float limit = far - 0.0025 - 0.1 * far * far;
    float top = mix(lit_at(texel, limit), lit_at(texel + ivec2(1, 0), limit), part.x);
    float low = mix(lit_at(texel + ivec2(0, 1), limit), lit_at(texel + ivec2(1, 1), limit), part.x);
    return mix(top, low, part.y);
}

void main() {
    vec4 texel = texture(s0, v_uv.xy);
    vec3 beam = textureProj(s1, v_cone).rgb * texture(s2, vec2(v_ramp.x, 0.5)).rgb * headlight.light_color.rgb * lamp_light();
    vec3 wetness = texel.a * v_rgba.a * textureProj(s3, v_mirror_uv).rgb;
    render_out(vec4((beam + v_rgba.rgb) * texel.rgb * 2.0 + wetness, 1.0));
}
