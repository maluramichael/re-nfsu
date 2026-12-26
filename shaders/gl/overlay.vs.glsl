layout(std140) uniform OverlayParams {
    mat4 clip;
} overlay;
in vec4 a_position;
in vec4 a_color0;
out vec4 v_color;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * overlay.clip);
    v_color = render_bgra(a_color0);
}
