// GLSL-Fassung von shaders/worldheadlight.vs.hlsl: vc[4] UvShift, vc[5..8] ObjToLamp.
out vec4 v_rgba;
out vec4 v_uv;
out vec4 v_cone;
out vec4 v_ramp;
void main() {
    vec4 lamp = mul4(a_position, 5);
    gl_Position = d3d_clip(mul4(a_position, 0));
    v_rgba = a_color0;
    v_uv = a_texcoord0 + vc[4];
    v_cone = lamp;
    v_ramp = vec4(lamp.w * 0.005 + 0.5, 0.0, 1.0, 1.0);
}
