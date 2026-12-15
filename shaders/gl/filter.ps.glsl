// GLSL-Fassung von shaders/filter.ps.hlsl: pc[0..3] = Gewichte.
uniform sampler2D s0;
uniform sampler2D s1;
uniform sampler2D s2;
uniform sampler2D s3;
in vec2 v_tap[4];
void main() {
    vec4 acc = texture(s0, v_tap[0]) * pc[0];
    acc += texture(s1, v_tap[1]) * pc[1];
    acc += texture(s2, v_tap[2]) * pc[2];
    acc += texture(s3, v_tap[3]) * pc[3];
    d3d_out(acc);
}
