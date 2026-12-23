// Native GLSL version of shaders/filter.ps.hlsl.
layout(std140) uniform FilterParams {
    vec4 weights[4];
} filter_params;
uniform sampler2D s0;
uniform sampler2D s1;
uniform sampler2D s2;
uniform sampler2D s3;
in vec2 v_tap[4];
void main() {
    vec4 acc = texture(s0, v_tap[0]) * filter_params.weights[0];
    acc += texture(s1, v_tap[1]) * filter_params.weights[1];
    acc += texture(s2, v_tap[2]) * filter_params.weights[2];
    acc += texture(s3, v_tap[3]) * filter_params.weights[3];
    render_out(acc);
}
