in vec4 a_position;
in vec4 a_color0;
in vec2 a_texcoord0;
out vec4 v_color;
out vec2 v_uv;
void main() {
    vec4 clip = render_pixel_to_clip(a_position.xy, a_position.z);
    float inv_w = 1.0 / a_position.w;
    gl_Position = vec4(clip.xyz * inv_w, inv_w);
    v_color = render_bgra(a_color0);
    v_uv = a_texcoord0;
}
