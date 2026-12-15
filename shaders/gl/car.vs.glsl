// GLSL-Fassung von shaders/car.vs.hlsl. Register: vc[0..3] ObjToClip, vc[4..7] ObjToView, vc[8] Auge, vc[9..18]
// Lichtpolynom, vc[19]/vc[20] Grundfarbe, vc[21]/vc[22] Glanz, vc[25] Exponenten.
out vec4 v_base;
out vec4 v_gloss;
out vec4 v_refl_dir;
out vec4 v_uv;
void main() {
    gl_Position = d3d_clip(mul4(a_position, 0));
    v_uv = a_texcoord0;

    vec3 nrm = a_normal.xyz;
    vec3 to_eye = vc[8].xyz - a_position.xyz;
    to_eye *= inversesqrt(dot(to_eye, to_eye));

    float facing = max(0.01, dot(to_eye, nrm));
    float gloss_curve = pow(facing, vc[25].x);
    float env_curve = pow(facing, vc[25].y);
    vec4 base_blend = vc[19] + facing * vc[20];
    vec4 gloss_blend = vc[21] + gloss_curve * vc[22];

    vec4 base = light_poly(9, nrm) * base_blend;
    base.w = base_blend.w;
    v_base = clamp(base * 0.5, 0.0, 1.0);

    vec3 mirror = 2.0 * facing * nrm - to_eye;
    vec4 m4 = vec4(mirror, 0.0);
    v_refl_dir = vec4(dot(m4, vc[4]), dot(m4, vc[5]), dot(m4, vc[6]), 1.0);

    vec4 at_mirror = light_poly(9, mirror);
    float strength = pow(clamp(at_mirror.w, 0.0, 1.0), vc[25].x);
    vec4 gloss;
    gloss.xyz = at_mirror.xyz * strength * gloss_blend.xyz * 0.5;
    gloss.w = env_curve;
    v_gloss = clamp(gloss, 0.0, 1.0);
}
