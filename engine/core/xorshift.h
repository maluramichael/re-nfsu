#pragma once
#include <cstdint>

namespace nfsu {

// Der Zufallszahlengeber des Originals (globaler Zustand 0x6f227c, z. B. in 0x564a80, 0x46d760, 0x51c569):
// liefert den alten Zustand und schaltet weiter.
inline uint32_t xorshift_next(uint32_t& state) {
    const uint32_t u = state;
    const uint32_t v = u ^ 0x1d872b41u;
    const uint32_t w = (v >> 5) ^ v;
    state = (w << 27) ^ w ^ v;
    return u;
}

}  // namespace nfsu
