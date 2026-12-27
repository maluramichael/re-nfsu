uniform vec4 render_viewport;
uniform vec2 render_inv_viewport;
uniform int render_alpha_enabled;
uniform int render_alpha_func;
uniform int render_alpha_ref;
out vec4 render_frag_color;

bool render_alpha_pass(int a) {
    int r = render_alpha_ref;
    switch (render_alpha_func) {
        case 0: return false;
        case 1: return a < r;
        case 2: return a == r;
        case 3: return a <= r;
        case 4: return a > r;
        case 5: return a != r;
        case 6: return a >= r;
        default: return true;
    }
}

void render_out(vec4 c) {
    // Targets with 8 bits cut off what is brighter than white, those of the enhanced look keep it. max also drops NaN.
    c = vec4(max(vec3(0.0), c.rgb), clamp(c.a, 0.0, 1.0));
    if (render_alpha_enabled != 0) {
        int a = int(c.a * 255.0 + 0.5);
        if (!render_alpha_pass(a)) discard;
    }
    render_frag_color = c;
}
