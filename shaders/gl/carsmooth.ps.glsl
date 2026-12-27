// Native GLSL version of shaders/carsmooth.ps.hlsl.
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
in vec2 v_uv;
in vec3 v_normal;
in vec3 v_to_eye;
in vec3 v_light;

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

// Some surfaces have a power of 0, and pow(0, 0) is undefined in GLSL.
float curve(float x, float power) {
    return power == 0.0 ? 1.0 : pow(x, power);
}

void main() {
    vec3 nrm = v_normal * inversesqrt(max(dot(v_normal, v_normal), 1e-10));
    vec3 to_eye = v_to_eye * inversesqrt(max(dot(v_to_eye, v_to_eye), 1e-10));
    float facing = max(0.01, dot(to_eye, nrm));
    vec3 mirror = 2.0 * facing * nrm - to_eye;

    vec4 base_blend = car.diffuse_min + facing * car.diffuse_range;
    vec4 surface = texture(s0, v_uv) * vec4(max(v_light, 0.0) * base_blend.rgb, base_blend.a);

    vec4 at_mirror = light_poly_at(car.light_poly, mirror);
    vec3 gloss_blend = car.specular_min.rgb + curve(facing, car.powers.x) * car.specular_range.rgb;
    vec3 gloss = max(at_mirror.rgb, 0.0) * curve(clamp(at_mirror.a, 0.0, 1.0), car.powers.x) * gloss_blend;

    vec3 env = texture(s1, (vec4(mirror, 0.0) * car.world_view).xyz).rgb *
               (car.envmap_min.rgb + curve(facing, car.powers.y) * car.envmap_range.rgb);
    vec3 lit = surface.rgb + surface.a * (0.5 * gloss + 4.0 * env);
    render_out(vec4(min(lit, vec3(car.powers.z)), surface.a));
}
