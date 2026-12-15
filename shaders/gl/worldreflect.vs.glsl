// GLSL-Fassung von shaders/worldreflect.vs.hlsl.
out vec4 v_rgba;
out vec4 v_uv;
out vec4 v_mirror_uv;
void main() {
    vec4 clip = mul4(a_position, 0);
    gl_Position = d3d_clip(clip);
    v_rgba = a_color0;
    v_uv = a_texcoord0;
    v_mirror_uv = vec4((clip.x + clip.w) * 0.5, (-clip.y + clip.w) * 0.5, clip.z, clip.w);
}
