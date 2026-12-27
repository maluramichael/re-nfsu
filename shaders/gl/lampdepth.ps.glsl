// Native GLSL version of shaders/lampdepth.ps.hlsl.
uniform sampler2D s0;
in vec4 v_rgba;
in vec2 v_uv;
in float v_distance;
void main() {
    render_out(vec4(vec3(v_distance), texture(s0, v_uv).a * v_rgba.a * 2.0));
}
