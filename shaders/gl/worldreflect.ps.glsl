// GLSL-Fassung von shaders/worldreflect.ps.hlsl: s0 Fläche, s1 Spiegelbild.
uniform sampler2D s0;
uniform sampler2D s1;
in vec4 v_rgba;
in vec4 v_uv;
in vec4 v_mirror_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    vec3 wetness = v_rgba.a * texel.a * textureProj(s1, v_mirror_uv).rgb;
    d3d_out(vec4(texel.rgb * v_rgba.rgb * 2.0 + wetness, 1.0));
}
