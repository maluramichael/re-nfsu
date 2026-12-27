layout(std140) uniform SpriteParams {
    vec4 blend;  // x: scale of the colour, y: added to it
} sprite_params;
uniform sampler2D s0;
in vec4 v_color;
in vec2 v_uv;
void main() {
    render_out(texture(s0, v_uv) * (v_color * sprite_params.blend.x + sprite_params.blend.y));
}
