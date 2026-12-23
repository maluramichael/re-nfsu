// Native GLSL version of shaders/filter.vs.hlsl.
in vec4 a_position;
in vec4 a_texcoord0;
in vec4 a_texcoord1;
in vec4 a_texcoord2;
in vec4 a_texcoord3;
out vec2 v_tap[4];
void main() {
    gl_Position = render_to_clip(a_position);
    v_tap[0] = a_texcoord0.xy;
    v_tap[1] = a_texcoord1.xy;
    v_tap[2] = a_texcoord2.xy;
    v_tap[3] = a_texcoord3.xy;
}
