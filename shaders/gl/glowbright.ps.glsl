// Native GLSL version of shaders/glowbright.ps.hlsl.
layout(std140) uniform FilterParams {
    vec4 threshold;
    vec4 unused[3];
} filter_params;
uniform sampler2D s0;
uniform sampler2D s1;
uniform sampler2D s2;
uniform sampler2D s3;
in vec2 v_tap[4];
void main() {
    vec3 sum = texture(s0, v_tap[0]).rgb + texture(s1, v_tap[1]).rgb + texture(s2, v_tap[2]).rgb +
               texture(s3, v_tap[3]).rgb;
    vec3 colour = clamp(sum * 0.25, 0.0, 8.0);
    float level = max(max(colour.r, colour.g), colour.b);
    render_out(vec4(colour * (max(level - filter_params.threshold.r, 0.0) / max(level, 0.001)), 1.0));
}
