// GLSL-Fassung von shaders/worldbone.vs.hlsl: vc[4] Auge im Objektraum, vc[5..14] Lichtpolynom, vc[15]/vc[16]
// Grundfarbe, ab vc[17] 16 Knochen zu je 4 Registern.
out vec4 v_rgba;
out vec4 v_uv;
void main() {
    int b0 = 17 + 4 * int(a_blendindices.x + 0.5);
    int b1 = 17 + 4 * int(a_blendindices.y + 0.5);
    int b2 = 17 + 4 * int(a_blendindices.z + 0.5);
    vec4 p = mul4(a_position, b0) * a_blendweight.x;
    p += mul4(a_position, b1) * a_blendweight.y;
    p += mul4(a_position, b2) * a_blendweight.z;
    // Die Normale folgt nur dem ersten Knochen, ohne Verschiebung.
    vec3 nin = a_normal.xyz;
    vec3 n = vec3(dot(nin, vc[b0].xyz), dot(nin, vc[b0 + 1].xyz), dot(nin, vc[b0 + 2].xyz));

    vec3 to_eye = vc[4].xyz - p.xyz;
    to_eye *= inversesqrt(dot(to_eye, to_eye));
    vec4 blend = vc[15] + dot(to_eye, n) * vc[16];
    vec4 light = light_poly(5, n) * blend;
    light.w = blend.w;

    gl_Position = d3d_clip(mul4(p, 0));
    v_rgba = clamp(light, 0.0, 1.0);   // Farbausgänge von vs_2_0 sind auf 0..1 begrenzt
    v_uv = a_texcoord0;
}
