// Bausteine, die mehrere Shader teilen. Eigene Formulierung; welche Rechnung des Spiels ein Shader nachbildet,
// steht in seinem Kopf (Effekt-Datei unter fx/ im Spielverzeichnis, nicht im Repo).
#ifndef NFSU_COMMON_HLSLI
#define NFSU_COMMON_HLSLI

// c0..c3: Objektraum -> Clipraum, Zeilenvektor mal Matrix wie in D3D. Ab c4 belegt jeder Shader selbst.
float4x4 ObjToClip : register(c0);

// Quadratisches Lichtpolynom: k[0] konstant, k[1..3] mal x², y², z², k[4..6] mal xy, zx, yz, k[7..9] mal x, y, z.
// Die zehn Koeffizienten baut gfx/car_lighting auf der CPU. Summiert wird von k[0] aufwärts (gleiche Rundung wie
// im Spiel).
float4 light_poly(float4 k[10], float3 d) {
    const float3 squares = d * d;
    const float3 products = d.xzy * d.yxz;  // (x*y, z*x, y*z)
    float4 sum = k[0];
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

// Clipraum -> projektive Bildschirm-UV für eine Textur mit derselben Kamera: u = (x + w) / 2, v = (w - y) / 2,
// gelesen mit tex2Dproj (teilt durch w).
float4 screen_uv(float4 clip) {
    return float4((float2(clip.x, -clip.y) + clip.w) * 0.5, clip.zw);
}

// Rampenkoordinate des Scheinwerferkegels aus der Tiefe vor dem Scheinwerfer: -100..100 m ergibt 0..1.
float4 ramp_coord(float depth) {
    return float4(depth * 0.005 + 0.5, 0.0, 1.0, 1.0);
}

#endif
