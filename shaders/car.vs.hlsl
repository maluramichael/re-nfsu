// Autolack, Vertexteil. Bildet die Rechnung des Auto-Effekts des Spiels nach (fx/car.efx, Technik "car",
// dort vs_1_1). Werte setzt engine/gfx/car_mesh.cpp je Material und Auto; sie stammen aus Speed.exe 0x40fae0
// (Material), 0x40f7c0 (Lichtkoeffizienten, Auge im Objektraum) und 0x410400 (Matrizen).
//
// Ablauf: Blickwinkel zur Fläche -> drei Blendkurven (Grundfarbe, Glanz, Umgebung); Grundfarbe aus dem
// Lichtpolynom an der Normale, Glanz aus demselben Polynom am Spiegelvektor. Weil vs_1_1 die Farbausgänge auf
// [0, 1] begrenzt, gehen beide Farben halbiert hinaus und der Pixelteil verdoppelt sie wieder.
#include "common.hlsli"

float4x4 ObjToView : register(c4);
float4 EyeInObject : register(c8);
float4 LightPoly[10] : register(c9);
float4 BaseLow : register(c19);     // Grundfarbe bei streifendem Blick
float4 BaseSpan : register(c20);    // Zuwachs bis zum senkrechten Blick
float4 GlossLow : register(c21);
float4 GlossSpan : register(c22);
float4 EnvLow : register(c23);      // nur im Pixelteil gebraucht, Register reserviert
float4 EnvSpan : register(c24);
float4 Exponents : register(c25);   // x: Glanz, y: Umgebung

struct Vertex {
    float4 pos : POSITION;
    float4 nrm : NORMAL;
    float4 unused : COLOR0;
    float4 uv : TEXCOORD0;
};

struct Interp {
    float4 clip : POSITION;
    float4 base : COLOR0;
    float4 gloss : COLOR1;     // rgb Glanz, a Umgebungsfaktor
    float4 reflDir : TEXCOORD0;  // Spiegelrichtung im Ansichtsraum für die Cubemap
    float4 uv : TEXCOORD1;
};

Interp main(Vertex v) {
    Interp r;
    r.clip = mul(v.pos, ObjToClip);
    r.uv = v.uv;

    const float3 nrm = v.nrm.xyz;
    float3 toEye = EyeInObject.xyz - v.pos.xyz;
    toEye *= rsqrt(dot(toEye, toEye));

    // Blickwinkel, nach unten bei 0.01 begrenzt, und seine zwei Potenzen.
    const float facing = max(0.01f, dot(toEye, nrm));
    const float glossCurve = pow(facing, Exponents.x);
    const float envCurve = pow(facing, Exponents.y);
    const float4 baseBlend = BaseLow + facing * BaseSpan;
    const float4 glossBlend = GlossLow + glossCurve * GlossSpan;

    float4 base = light_poly(LightPoly, nrm) * baseBlend;
    base.w = baseBlend.w;
    r.base = saturate(base * 0.5f);

    const float3 mirror = 2.0f * facing * nrm - toEye;
    r.reflDir = float4(mul(float4(mirror, 0.0f), ObjToView).xyz, 1.0f);

    // Glanz: Polynom am Spiegelvektor, Stärke aus seinem Alphakanal hoch Glanzexponent.
    const float4 atMirror = light_poly(LightPoly, mirror);
    const float strength = pow(saturate(atMirror.w), Exponents.x);
    float4 gloss;
    gloss.xyz = atMirror.xyz * strength * glossBlend.xyz * 0.5f;
    gloss.w = envCurve;
    r.gloss = saturate(gloss);
    return r;
}
