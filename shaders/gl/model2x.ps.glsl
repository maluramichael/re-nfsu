uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    render_out(vec4(texel.rgb * v_rgba.rgb * 2.0, texel.a * v_rgba.a));
}
