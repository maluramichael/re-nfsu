// Quads in screen coordinates (engine/gfx/sprite.cpp): menus, HUD, border, map, movies. There is no vertex part, the
// vertices are already transformed (POSITIONT). texel * (colour * x + y): 1, 0 modulate; 2, 0 modulate twice as bright;
// 0, 1 the texture alone.
float4 Blend : register(c0);
sampler image : register(s0);

float4 main(float4 rgba : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return tex2D(image, uv) * (rgba * Blend.x + Blend.y);
}
