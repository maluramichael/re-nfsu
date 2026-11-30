// Gemeinsame Hilfen für alle Shader (eigene Fassung, keine Original-.efx im Repo).
// Die Original-Effekte liegen verschleiert im Spielverzeichnis unter fx/*.efx (Bytes XOR 0xAA) und
// dienen als Vorlage für die Rechnung; jede Datei hier nennt die .efx, deren Rechnung sie nachbildet.
#ifndef NFSU_COMMON_HLSLI
#define NFSU_COMMON_HLSLI

// Konstantenregister: c0..c3 WorldViewProj (Zeilen wie D3D, mul(pos, m)), ab c4 je Shader frei.
float4x4 WorldViewProj : register(c0);

#endif
