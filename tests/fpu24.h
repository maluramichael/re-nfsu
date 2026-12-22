#pragma once
// Wie im Spiel: Direct3D stellt die FPU beim Anlegen des Geräts auf 24 Bit (engine/gfx/device.cpp). Rennsimulationen
// in Tests hängen sonst davon ab, ob vorher ein Fall ein Gerät angelegt hat (Zeitfahrt Event 7: 136,8 statt 127,5 s;
// traffic_race_sim bestand nur nach anderen Fällen). Gilt für die Lebenszeit des Objekts, danach wie vorher.
#ifdef _WIN32
#include <float.h>

struct Fpu24 {
    unsigned int before = 0;
    Fpu24() {
        unsigned int now = 0;
        _controlfp_s(&before, 0, 0);
        _controlfp_s(&now, _PC_24, _MCW_PC);
    }
    ~Fpu24() {
        unsigned int now = 0;
        _controlfp_s(&now, before, _MCW_PC);
    }
    Fpu24(const Fpu24&) = delete;
    Fpu24& operator=(const Fpu24&) = delete;
};
#else
// arm64 has no x87 unit: float is always computed in single precision, as Windows does with 24 bits.
struct Fpu24 {
    Fpu24() {}
    ~Fpu24() {}  // nicht trivial: sonst meldet der Compiler jede Variable als unbenutzt
    Fpu24(const Fpu24&) = delete;
    Fpu24& operator=(const Fpu24&) = delete;
};
#endif
