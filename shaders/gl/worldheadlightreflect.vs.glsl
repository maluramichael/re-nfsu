// Native GLSL version of shaders/worldheadlightreflect.vs.hlsl: per-instance clip and lamp clip.
layout(std140) uniform HeadlightTransform {
    vec4 uv_shift;
    vec4 light_color;
    mat4 clip[8];
    mat4 lamp_clip[8];
} headlight;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec4 v_uv;
out vec4 v_cone;
out vec4 v_ramp;
out vec4 v_mirror_uv;
void main() {
    int instance = gl_InstanceID;
    vec4 clip = vec4(a_position.xyz, 1.0) * headlight.clip[instance];
    vec4 lamp = vec4(a_position.xyz, 1.0) * headlight.lamp_clip[instance];
    gl_Position = render_to_clip(clip);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0;
    v_cone = lamp;
    v_ramp = vec4(lamp.w * 0.005 + 0.5, 0.0, 1.0, 1.0);
    v_mirror_uv = vec4((clip.x + clip.w) * 0.5, (-clip.y + clip.w) * 0.5, clip.z, clip.w);
}
