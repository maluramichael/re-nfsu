#pragma once
#include <cstdint>
#include <string_view>

namespace nfsu {

// bStringHash des Spiels (Speed.exe 0x567ca0): h = h * 33 + Zeichen, Start 0xFFFFFFFF.
// Damit werden Texturen, Solids und Materialien adressiert.
// Quelle: Caliko06 docs/re/car_assets.md (Kopf), census/names.tsv (0x567ca0 bStringHashSeeded).
constexpr uint32_t string_hash(std::string_view s, uint32_t seed = 0xFFFFFFFFu) {
    uint32_t h = seed;
    for (char c : s) h = h * 33u + static_cast<uint8_t>(c);
    return h;
}

}  // namespace nfsu
