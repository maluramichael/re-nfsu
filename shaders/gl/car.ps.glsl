// Native GLSL version of shaders/car.ps.hlsl.
layout(std140) uniform CarParams {
    mat4 clip;
    mat4 world_view;
    vec4 local_eye;
    vec4 diffuse_min;
    vec4 diffuse_range;
    vec4 specular_min;
    vec4 specular_range;
    vec4 envmap_min;
    vec4 envmap_range;
    vec4 powers;
    vec4 light_poly[10];
} car;
uniform sampler2D s0;
uniform samplerCube s1;
in vec4 v_base;
in vec4 v_gloss;
in vec4 v_refl_dir;
in vec4 v_uv;
void main() {
    vec4 surface = texture(s0, v_uv.xy) * v_base;
    vec3 env = texture(s1, v_refl_dir.xyz).xyz * (2.0 * (car.envmap_min.xyz + v_gloss.w * car.envmap_range.xyz));
    vec4 result = 2.0 * surface;
    result.xyz += 2.0 * surface.w * (v_gloss.xyz + 2.0 * env);
    if (any(isnan(result))) result = vec4(0.0);
    render_out(result);
}
