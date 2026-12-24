// Native GLSL version of shaders/car.vs.hlsl.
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
in vec4 a_position;
in vec4 a_normal;
in vec4 a_texcoord0;
out vec4 v_base;
out vec4 v_gloss;
out vec4 v_refl_dir;
out vec4 v_uv;

vec4 light_poly_at(vec4 k[10], vec3 d) {
    vec3 squares = d * d;
    vec3 products = vec3(d.x * d.y, d.z * d.x, d.y * d.z);
    vec4 sum = k[0];
    sum += k[1] * squares.x;
    sum += k[2] * squares.y;
    sum += k[3] * squares.z;
    sum += k[4] * products.x;
    sum += k[5] * products.y;
    sum += k[6] * products.z;
    sum += k[7] * d.x;
    sum += k[8] * d.y;
    sum += k[9] * d.z;
    return sum;
}

void main() {
    gl_Position = render_to_clip(vec4(a_position.xyz, 1.0) * car.clip);
    v_uv = a_texcoord0;

    vec3 nrm = a_normal.xyz;
    float nrm_len2 = dot(nrm, nrm);
    nrm = nrm_len2 > 1e-10 ? nrm * inversesqrt(nrm_len2) : vec3(0.0, 0.0, 1.0);
    vec3 to_eye = car.local_eye.xyz - a_position.xyz;
    to_eye *= inversesqrt(max(dot(to_eye, to_eye), 1e-10));

    float facing = max(0.01, dot(to_eye, nrm));
    float gloss_curve = pow(facing, car.powers.x);
    float env_curve = pow(facing, car.powers.y);
    vec4 base_blend = car.diffuse_min + facing * car.diffuse_range;
    vec4 gloss_blend = car.specular_min + gloss_curve * car.specular_range;

    vec4 base = light_poly_at(car.light_poly, nrm) * base_blend;
    base.w = base_blend.w;
    v_base = clamp(base * 0.5, 0.0, 1.0);

    vec3 mirror = 2.0 * facing * nrm - to_eye;
    vec4 m4 = vec4(mirror, 0.0);
    v_refl_dir = vec4((m4 * car.world_view).xyz, 1.0);

    vec4 at_mirror = light_poly_at(car.light_poly, mirror);
    // pow(0, 0) is undefined in GLSL; D3D9 saturate(0)^0 evaluated to 1.
    float strength = car.powers.x == 0.0 ? 1.0 : pow(clamp(at_mirror.w, 0.0, 1.0), car.powers.x);
    vec4 gloss;
    gloss.xyz = at_mirror.xyz * strength * gloss_blend.xyz * 0.5;
    gloss.w = env_curve;
    v_gloss = clamp(gloss, 0.0, 1.0);
}
