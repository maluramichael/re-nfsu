// Native GLSL version of shaders/worldheadlightreflect.ps.hlsl.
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
in vec4 v_rgba;
in vec4 v_uv;
in vec4 v_cone;
in vec4 v_ramp;
in vec4 v_mirror_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    vec3 beam = textureProj(s1, v_cone).rgb * texture(s2, vec2(v_ramp.x, 0.5)).rgb * headlight.light_color.rgb;
    vec3 wetness = texel.a * v_rgba.a * textureProj(s3, v_mirror_uv).rgb;
    render_out(vec4((beam + v_rgba.rgb) * texel.rgb * 2.0 + wetness, 1.0));
}
