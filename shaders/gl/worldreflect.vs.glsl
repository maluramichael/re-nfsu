// Native GLSL version of shaders/worldreflect.vs.hlsl.
layout(std140) uniform WorldTransform {
    vec4 uv_shift;
    mat4 clip[4];
} world;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec4 v_uv;
out vec4 v_mirror_uv;
void main() {
    vec4 clip = vec4(a_position.xyz, 1.0) * world.clip[gl_InstanceID];
    gl_Position = render_to_clip(clip);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0;
    v_mirror_uv = vec4((clip.x + clip.w) * 0.5, (-clip.y + clip.w) * 0.5, clip.z, clip.w);
}
