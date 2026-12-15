// GLSL-Fassung von shaders/world.vs.hlsl: vc[4] = UvShift.
out vec4 v_rgba;
out vec4 v_uv;
void main() {
    gl_Position = d3d_clip(mul4(a_position, 0));
    v_rgba = a_color0;
    v_uv = a_texcoord0 + vc[4];
}
