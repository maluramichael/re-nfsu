// GLSL-Fassung von shaders/world.ps.hlsl.
uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    d3d_out(texture(s0, v_uv.xy) * v_rgba * 2.0);
}
