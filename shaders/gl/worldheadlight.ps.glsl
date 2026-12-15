// GLSL-Fassung von shaders/worldheadlight.ps.hlsl: pc[0] Lichtfarbe; s0 Fläche, s1 Kegel, s2 Rampe (64 x 1).
uniform sampler2D s0;
uniform sampler2D s1;
uniform sampler2D s2;
in vec4 v_rgba;
in vec4 v_uv;
in vec4 v_cone;
in vec4 v_ramp;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    vec4 beam = textureProj(s1, v_cone) * texture(s2, vec2(v_ramp.x, 0.5)) * pc[0];
    vec4 lit = (beam + v_rgba) * texel * 2.0;
    d3d_out(vec4(lit.rgb, texel.a * v_rgba.a * 2.0));
}
