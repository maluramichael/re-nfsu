// Nachbau von vertex_shader aus fx/filter.efx (Speed.exe, Effekt-Slot 6): Position unverändert durchreichen
// (die Ecken liegen schon im Clipraum bei -1..1), vier Texturkoordinaten durchreichen. Das Nebel-Feld der .efx
// (fog = 1) fehlt hier: Nebel ist im PC-Spiel nie eingeschaltet (render_pc.md, 0x408bb0 setzt FOGENABLE 0).
struct VsIn {
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 tex0 : TEXCOORD0;
    float2 tex1 : TEXCOORD1;
    float2 tex2 : TEXCOORD2;
    float2 tex3 : TEXCOORD3;
};

struct VsOut {
    float4 position : POSITION;
    float2 tex0 : TEXCOORD0;
    float2 tex1 : TEXCOORD1;
    float2 tex2 : TEXCOORD2;
    float2 tex3 : TEXCOORD3;
};

VsOut main(VsIn i) {
    VsOut o;
    o.position = i.position;
    o.tex0 = i.tex0;
    o.tex1 = i.tex1;
    o.tex2 = i.tex2;
    o.tex3 = i.tex3;
    return o;
}
