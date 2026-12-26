layout(std140) uniform SpriteParams {
    int sprite_mode;
    int pad0;
    int pad1;
    int pad2;
} sprite_params;
uniform sampler2D s0;
in vec4 v_color;
in vec2 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv);
    vec4 c;
    if (sprite_params.sprite_mode == 0) c = texel * v_color;
    else if (sprite_params.sprite_mode == 1) c = clamp(texel * v_color * 2.0, 0.0, 1.0);
    else c = texel;
    render_out(c);
}
