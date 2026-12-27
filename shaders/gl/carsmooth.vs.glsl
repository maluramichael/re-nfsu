// Native GLSL version of shaders/carsmooth.vs.hlsl.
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
out vec2 v_uv;
out vec3 v_normal;
out vec3 v_to_eye;
out vec3 v_light;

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
    v_uv = a_texcoord0.xy;
    v_normal = a_normal.xyz;
    v_to_eye = car.local_eye.xyz - a_position.xyz;
    v_light = light_poly_at(car.light_poly, a_normal.xyz).rgb;
}
