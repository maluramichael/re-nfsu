// GLSL-Fassung von shaders/filter.vs.hlsl: Ecken schon im Clipraum, vier Abgriff-Koordinaten (TEXCOORD0..3).
out vec2 v_tap[4];
void main() {
    gl_Position = d3d_clip(a_position);
    v_tap[0] = a_texcoord0.xy;
    v_tap[1] = a_texcoord1.xy;
    v_tap[2] = a_texcoord2.xy;
    v_tap[3] = a_texcoord3.xy;
}
