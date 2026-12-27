// Native GLSL version of shaders/glowcompose.ps.hlsl.
layout(std140) uniform FilterParams {
    vec4 strength;
    vec4 unused[3];
} filter_params;
uniform sampler2D s0;
uniform sampler2D s1;
in vec2 v_tap[4];
void main() {
    float noise = fract(sin(dot(v_tap[0], vec2(1129.898, 7823.3))) * 4375.85) - 0.5;
    vec3 lit = texture(s0, v_tap[0]).rgb + texture(s1, v_tap[1]).rgb * filter_params.strength.r;
    render_out(vec4(lit + noise * filter_params.strength.g, 1.0));
}
