// Native GLSL version of shaders/consolegamma.ps.hlsl.
uniform sampler2D s0;
uniform sampler2D s1;
in vec2 v_tap[4];
void main() {
    vec3 at = texture(s0, v_tap[0]).rgb * (255.0 / 256.0) + 0.5 / 256.0;
    render_out(vec4(texture(s1, vec2(at.r, 0.5)).r, texture(s1, vec2(at.g, 0.5)).g, texture(s1, vec2(at.b, 0.5)).b,
                    1.0));
}
