// Bildfilter, Vertexteil (Unschärfe-Kette, nachgebildet nach fx/filter.efx, Effekt-Slot 6 in Speed.exe).
// Die Ecken kommen schon im Clipraum (-1..1); weitergereicht werden sie und die vier Abgriff-Koordinaten.
// Nebel gibt es nicht: das PC-Spiel schaltet ihn nie ein (0x408bb0 setzt FOGENABLE 0, Caliko06 render_pc.md).
struct Corner {
    float4 clip : POSITION;
    float4 unused : COLOR0;
    float2 tap[4] : TEXCOORD0;
};

struct Taps {
    float4 clip : POSITION;
    float2 tap[4] : TEXCOORD0;
};

Taps main(Corner c) {
    Taps t;
    t.clip = c.clip;
    t.tap = c.tap;
    return t;
}
