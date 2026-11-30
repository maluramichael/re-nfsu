// Partikel und Lichtschein zeichnet das Spiel mit dem Welt-Effekt (Slot 0, fx/world.efx; Particles_DrawSystem
// 0x404316 wählt 0x71abb8, der Lichtschein läuft über die Renderqueue mit Weltmatrix = Einheit).
// Rechnung wie vertex_shader in world.efx: Position mal WorldViewProj, Farbe und uv durchreichen
// (TextureOffset ist für diese Texturen 0 und fehlt hier).
#include "common.hlsli"

struct VsIn {
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

struct VsOut {
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

VsOut main(VsIn i) {
    VsOut o;
    o.position = mul(i.position, WorldViewProj);
    o.color = i.color;
    o.uv = i.uv;
    return o;
}
