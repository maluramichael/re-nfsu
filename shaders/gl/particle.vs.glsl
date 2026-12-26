// Native GLSL version of shaders/particle.vs.hlsl.
layout(std140) uniform ViewProj {
    mat4 view_proj;
} vp;
in vec4 a_position;
in vec4 a_color0;
in vec4 a_texcoord0;
out vec4 v_rgba;
out vec2 v_uv;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * vp.view_proj);
    v_rgba = render_bgra(a_color0);
    v_uv = a_texcoord0.xy;
}
