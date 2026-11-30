// Vertexshader der Autos: Rechnung von fx/car.efx, Technik "car" (vertex_shader, im Spiel vs_1_1), Zeile für Zeile.
// Eingaben je Material und Auto setzt engine/gfx/car_mesh.cpp (Registerbelegung siehe dort), die Werte kommen aus
// Speed.exe 0x40fae0 (Material), 0x40f7c0 (HarmonicCoeff, LocalEyePos) und 0x410400 (Matrizen).
// Die Farbausgaben COLOR0/COLOR1 klemmen auf [0, 1] wie in vs_1_1; deshalb halbiert car.efx hier und verdoppelt im
// Pixelshader.
#include "common.hlsli"

float4x4 WorldView : register(c4);
float4 LocalEyePos : register(c8);
float4 HarmonicCoeff[10] : register(c9);
float4 DiffuseMin : register(c19);
float4 DiffuseRange : register(c20);
float4 SpecularMin : register(c21);
float4 SpecularRange : register(c22);
float4 EnvmapMin : register(c23);
float4 EnvmapRange : register(c24);
float4 Powers : register(c25);  // x = SpecularPower, y = EnvmapPower

struct VsIn {
    float4 position : POSITION;
    float4 normal : NORMAL;
    float4 color : COLOR0;  // wie in car.efx ungenutzt
    float4 texcoord : TEXCOORD0;
};

struct VsOut {
    float4 position : POSITION;
    float4 diffuse_color : COLOR0;
    float4 specular_color : COLOR1;
    float4 t0 : TEXCOORD0;  // Spiegelvektor im Ansichtsraum (Cubemap)
    float4 t1 : TEXCOORD1;  // Textur-UV
};

VsOut main(VsIn i) {
    VsOut o;
    o.position = mul(i.position, WorldViewProj);
    o.t1 = i.texcoord;

    float3 n = i.normal.xyz;
    float3 view_vector = LocalEyePos.xyz - i.position.xyz;
    view_vector *= rsqrt(dot(view_vector, view_vector));

    float vdotn = dot(view_vector, n);
    vdotn = max(0.01f, vdotn);
    float specvdotn = pow(vdotn, Powers.x);
    float envvdotn = pow(vdotn, Powers.y);

    float4 diffuse_scale = DiffuseMin + vdotn * DiffuseRange;
    float4 specular_scale = SpecularMin + specvdotn * SpecularRange;

    // Diffus aus den Kugelflächenfunktionen der Normale.
    float3 nn = n * n;
    float3 nc = float3(n.x * n.y, n.z * n.x, n.y * n.z);
    float4 diffuse = HarmonicCoeff[0];
    diffuse += HarmonicCoeff[1] * nn.x;
    diffuse += HarmonicCoeff[2] * nn.y;
    diffuse += HarmonicCoeff[3] * nn.z;
    diffuse += HarmonicCoeff[4] * nc.x;
    diffuse += HarmonicCoeff[5] * nc.y;
    diffuse += HarmonicCoeff[6] * nc.z;
    diffuse += HarmonicCoeff[7] * n.x;
    diffuse += HarmonicCoeff[8] * n.y;
    diffuse += HarmonicCoeff[9] * n.z;
    diffuse *= diffuse_scale;
    diffuse.w = diffuse_scale.w;
    o.diffuse_color = saturate(diffuse * 0.5f);

    float3 refl = 2.0f * vdotn * n - view_vector;
    o.t0.xyz = mul(float4(refl, 0.0f), WorldView).xyz;
    o.t0.w = 1.0f;

    // Glanz aus denselben Koeffizienten am Spiegelvektor, Helligkeit aus dem w-Kanal.
    float3 rr = refl * refl;
    float3 rc = float3(refl.x * refl.y, refl.z * refl.x, refl.y * refl.z);
    float4 specular = HarmonicCoeff[0];
    specular += HarmonicCoeff[1] * rr.x;
    specular += HarmonicCoeff[2] * rr.y;
    specular += HarmonicCoeff[3] * rr.z;
    specular += HarmonicCoeff[4] * rc.x;
    specular += HarmonicCoeff[5] * rc.y;
    specular += HarmonicCoeff[6] * rc.z;
    specular += HarmonicCoeff[7] * refl.x;
    specular += HarmonicCoeff[8] * refl.y;
    specular += HarmonicCoeff[9] * refl.z;
    specular.w = saturate(specular.w);
    float specular_lum = pow(specular.w, Powers.x);

    o.specular_color.xyz = specular.xyz * specular_lum * specular_scale.xyz * 0.5f;
    o.specular_color.w = envvdotn;
    o.specular_color = saturate(o.specular_color);
    return o;
}
