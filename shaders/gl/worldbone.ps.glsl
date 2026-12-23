// Native GLSL version of shaders/worldbone.ps.hlsl.
uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    render_out(vec4(v_rgba.rgb * texel.rgb * 2.0, texel.a * v_rgba.a * 2.0));
}
