layout(std140) uniform ProbeTransform {
    mat4 view_proj;
} probe;
in vec4 a_position;
void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * probe.view_proj);
}
