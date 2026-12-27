// Native GLSL version of shaders/worldbone.vs.hlsl.
struct Placement {
    mat4 clip;
    vec4 local_eye;
};
layout(std140) uniform BoneParams {
    vec4 diffuse_min;
    vec4 diffuse_range;
    vec4 light_poly[10];
    mat4 bones[16];
    Placement at[8];
} bone;
in vec4 a_position;
in vec4 a_normal;
in vec4 a_color0;
in vec4 a_texcoord0;
in vec4 a_blendweight;
in vec4 a_blendindices;
out vec4 v_rgba;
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
    int instance = gl_InstanceID;
    int b0 = int(a_blendindices.x + 0.5);
    int b1 = int(a_blendindices.y + 0.5);
    int b2 = int(a_blendindices.z + 0.5);
    vec4 pos = vec4(a_position.xyz, 1.0);
    vec4 p = (pos * bone.bones[b0]) * a_blendweight.x;
    p += (pos * bone.bones[b1]) * a_blendweight.y;
    p += (pos * bone.bones[b2]) * a_blendweight.z;
    vec3 nin = a_normal.xyz;
    vec3 n = (vec4(nin, 0.0) * bone.bones[b0]).xyz;

    vec3 to_eye = bone.at[instance].local_eye.xyz - p.xyz;
    to_eye *= inversesqrt(max(dot(to_eye, to_eye), 1e-10));
    vec4 blend = bone.diffuse_min + dot(to_eye, n) * bone.diffuse_range;
    vec4 light = light_poly_at(bone.light_poly, n) * blend;
    light.w = blend.w;

    gl_Position = render_to_clip(p * bone.at[instance].clip);
    v_rgba = clamp(light, 0.0, 1.0);
    v_uv = a_texcoord0;
}
