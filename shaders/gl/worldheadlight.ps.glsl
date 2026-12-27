// Native GLSL version of shaders/worldheadlight.ps.hlsl.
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
in vec4 v_rgba;
in vec4 v_uv;
in vec4 v_cone;
in vec4 v_ramp;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    vec4 beam = textureProj(s1, v_cone) * texture(s2, vec2(v_ramp.x, 0.5)) * headlight.light_color;
    vec4 lit = (beam + v_rgba) * texel * 2.0;
    render_out(vec4(lit.rgb, texel.a * v_rgba.a * 2.0));
}
