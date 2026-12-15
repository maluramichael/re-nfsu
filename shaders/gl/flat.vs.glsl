// GLSL-Fassung von shaders/flat.vs.hlsl (macOS, siehe docs/macos.md). Register wie dort: vc[0..3] = ObjToClip.
out vec4 v_rgba;
out vec2 v_uv;
void main() {
    gl_Position = d3d_clip(mul4(a_position, 0));
    v_rgba = a_color0;
    v_uv = a_texcoord0.xy;
}
