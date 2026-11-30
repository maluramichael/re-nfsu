// Partikel und Lichtschein. Das Spiel zeichnet beides mit seinem Welt-Effekt (Slot 0; Particles_DrawSystem
// 0x404316 wählt 0x71abb8, der Lichtschein läuft über die Renderqueue mit Einheits-Weltmatrix). Die UV-Verschiebung
// des Welt-Effekts ist für diese Texturen 0 und entfällt, damit ist es dieselbe Rechnung wie flat.vs.hlsl.
#include "common.hlsli"

struct Sprite {
    float4 pos : POSITION;
    float4 rgba : COLOR0;
    float2 uv : TEXCOORD0;
};

Sprite main(Sprite s) {
    Sprite r = s;
    r.pos = mul(s.pos, ObjToClip);
    return r;
}
