// GLSL-Fassung von shaders/particle.ps.hlsl.
uniform sampler2D s0;
in vec4 v_rgba;
in vec2 v_uv;
void main() {
    d3d_out(texture(s0, v_uv) * v_rgba * 2.0);
}
