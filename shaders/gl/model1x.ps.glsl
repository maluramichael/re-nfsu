uniform sampler2D s0;
in vec4 v_rgba;
in vec4 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv.xy);
    render_out(vec4(texel.rgb * v_rgba.rgb, texel.a * v_rgba.a));
}
