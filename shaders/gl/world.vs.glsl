// Native GLSL version of shaders/world.vs.hlsl: WorldTransform holds ObjToClip and UvShift.
layout(std140) uniform WorldTransform {
    mat4 clip;
    vec4 uv_shift;
} world;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec4 v_uv;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * world.clip);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0 + world.uv_shift;
}
