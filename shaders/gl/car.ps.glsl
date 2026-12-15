// GLSL-Fassung von shaders/car.ps.hlsl: pc[0] EnvLow, pc[1] EnvSpan; s0 Lack, s1 Cubemap der Umgebung.
uniform sampler2D s0;
uniform samplerCube s1;
in vec4 v_base;
in vec4 v_gloss;
in vec4 v_refl_dir;
in vec4 v_uv;
void main() {
    vec4 surface = texture(s0, v_uv.xy) * v_base;
    vec3 env = texture(s1, v_refl_dir.xyz).xyz * (2.0 * (pc[0].xyz + v_gloss.w * pc[1].xyz));
    vec4 result = 2.0 * surface;
    result.xyz += 2.0 * surface.w * (v_gloss.xyz + 2.0 * env);
    d3d_out(result);
}
