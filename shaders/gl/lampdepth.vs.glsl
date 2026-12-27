// Native GLSL version of shaders/lampdepth.vs.hlsl.
layout(std140) uniform WorldTransform {
    vec4 uv_shift;
    mat4 clip[8];
} world;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec2 v_uv;
out float v_distance;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * world.clip[gl_InstanceID]);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0.xy;
    v_distance = gl_Position.w * 0.01;
}
