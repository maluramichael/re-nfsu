// Native GLSL version of shaders/flat.ps.hlsl.
uniform sampler2D s0;
in vec4 v_rgba;
in vec2 v_uv;
void main() {
    render_out(v_rgba * texture(s0, v_uv));
}
