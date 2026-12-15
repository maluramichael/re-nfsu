// GLSL-Fassung von shaders/worldheadlightreflect.vs.hlsl: vc[5..8] ObjToLamp.
out vec4 v_rgba;
out vec4 v_uv;
out vec4 v_cone;
out vec4 v_ramp;
out vec4 v_mirror_uv;
void main() {
    vec4 clip = mul4(a_position, 0);
    vec4 lamp = mul4(a_position, 5);
    gl_Position = d3d_clip(clip);
    v_rgba = a_color0;
    v_uv = a_texcoord0;
    v_cone = lamp;
    v_ramp = vec4(lamp.w * 0.005 + 0.5, 0.0, 1.0, 1.0);
    // screen_uv: Spiegeltextur im selben Ausschnitt, Zeile 0 oben (wie unter Direct3D, siehe gl_internal.h).
    v_mirror_uv = vec4((clip.x + clip.w) * 0.5, (-clip.y + clip.w) * 0.5, clip.z, clip.w);
}
