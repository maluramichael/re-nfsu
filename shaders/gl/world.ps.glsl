// Native GLSL version of shaders/world.ps.hlsl.
uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    render_out(texture(s0, v_uv.xy) * v_rgba * 2.0);
}
