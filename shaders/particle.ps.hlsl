// pixel_shader aus fx/world.efx: Textur mal Eckenfarbe mal 2, Alpha ebenso. Deshalb halbiert das Spiel das
// Partikel-Alpha vor dem Schreiben (0x40463c) und die Farben der Kurven liegen um 128 für "unverändert".
sampler diffuse : register(s0);

float4 main(float4 color : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return tex2D(diffuse, uv) * color * 2;
}
