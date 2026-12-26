uniform vec4 render_viewport;
uniform vec2 render_inv_viewport;
uniform int render_alpha_enabled;
uniform int render_alpha_func;
uniform int render_alpha_ref;
// Legacy-style projection input: clip z in [0,w], y up, rasterized into row-0-top targets.
vec4 render_to_clip(vec4 c) {
    c.z = 2.0 * c.z - c.w;
    c.y = -c.y;
    c.xy += render_inv_viewport * c.w;
    return c;
}
// Top-left pixel coordinates (0..viewport) to the renderer's row-0-top clip space.
vec4 render_pixel_to_clip(vec2 pixel, float z) {
    vec2 ndc = (pixel + 0.5 - render_viewport.xy) / render_viewport.zw * 2.0 - 1.0;
    return vec4(ndc, 2.0 * z - 1.0, 1.0);
}
// Normalized BGRA vertex bytes (D3DCOLOR order) to RGBA.
vec4 render_bgra(vec4 c) {
    return c.bgra;
}
