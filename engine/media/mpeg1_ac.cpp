#include "media/mpeg1_ac.h"

#include <array>

namespace nfsu::media {
namespace {

struct Code {
    uint16_t value;
    uint8_t bits;
};

// ISO 11172-2 Tabelle B.5, geordnet nach Lauf und darin nach Betrag ab 1.
constexpr int kRuns = 32;
constexpr int kLevelsPerRun[kRuns] = {40, 18, 5, 4, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2,
                                      2,  1,  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
constexpr Code kCodes[] = {
    // Lauf 0
    {0x03, 2},
    {0x04, 4},
    {0x05, 5},
    {0x06, 7},
    {0x26, 8},
    {0x21, 8},
    {0x0a, 10},
    {0x1d, 12},
    {0x18, 12},
    {0x13, 12},
    {0x10, 12},
    {0x1a, 13},
    {0x19, 13},
    {0x18, 13},
    {0x17, 13},
    {0x1f, 14},
    {0x1e, 14},
    {0x1d, 14},
    {0x1c, 14},
    {0x1b, 14},
    {0x1a, 14},
    {0x19, 14},
    {0x18, 14},
    {0x17, 14},
    {0x16, 14},
    {0x15, 14},
    {0x14, 14},
    {0x13, 14},
    {0x12, 14},
    {0x11, 14},
    {0x10, 14},
    {0x18, 15},
    {0x17, 15},
    {0x16, 15},
    {0x15, 15},
    {0x14, 15},
    {0x13, 15},
    {0x12, 15},
    {0x11, 15},
    {0x10, 15},
    // Lauf 1
    {0x03, 3},
    {0x06, 6},
    {0x25, 8},
    {0x0c, 10},
    {0x1b, 12},
    {0x16, 13},
    {0x15, 13},
    {0x1f, 15},
    {0x1e, 15},
    {0x1d, 15},
    {0x1c, 15},
    {0x1b, 15},
    {0x1a, 15},
    {0x19, 15},
    {0x13, 16},
    {0x12, 16},
    {0x11, 16},
    {0x10, 16},
    // Läufe 2 bis 6
    {0x05, 4},
    {0x04, 7},
    {0x0b, 10},
    {0x14, 12},
    {0x14, 13},
    {0x07, 5},
    {0x24, 8},
    {0x1c, 12},
    {0x13, 13},
    {0x06, 5},
    {0x0f, 10},
    {0x12, 12},
    {0x07, 6},
    {0x09, 10},
    {0x12, 13},
    {0x05, 6},
    {0x1e, 12},
    {0x14, 16},
    // Läufe 7 bis 16
    {0x04, 6},
    {0x15, 12},
    {0x07, 7},
    {0x11, 12},
    {0x05, 7},
    {0x11, 13},
    {0x27, 8},
    {0x10, 13},
    {0x23, 8},
    {0x1a, 16},
    {0x22, 8},
    {0x19, 16},
    {0x20, 8},
    {0x18, 16},
    {0x0e, 10},
    {0x17, 16},
    {0x0d, 10},
    {0x16, 16},
    {0x08, 10},
    {0x15, 16},
    // Läufe 17 bis 31
    {0x1f, 12},
    {0x1a, 12},
    {0x19, 12},
    {0x17, 12},
    {0x16, 12},
    {0x1f, 13},
    {0x1e, 13},
    {0x1d, 13},
    {0x1c, 13},
    {0x1b, 13},
    {0x1f, 16},
    {0x1e, 16},
    {0x1d, 16},
    {0x1c, 16},
    {0x1b, 16},
};
constexpr Code kEndOfBlock = {0x02, 2};
constexpr Code kEscape = {0x01, 6};

// Zweistufig: Codes bis 8 Bit beginnen nie mit sechs Nullen, alle längeren (10 bis 16 Bit) immer. Die kurze
// Tafel wird mit den oberen 8 Bit indiziert, die lange mit den unteren 10 von 16.
struct Tables {
    std::array<AcSymbol, 256> head{};
    std::array<AcSymbol, 1024> tail{};

    void add(Code code, AcSymbol symbol) {
        symbol.bits = code.bits;
        const uint32_t first = uint32_t(code.value) << (16 - code.bits);
        const uint32_t last = first + (1u << (16 - code.bits)) - 1;
        if (first < 0x400) {
            for (uint32_t v = first; v <= last; ++v) tail[v] = symbol;
        } else {
            for (uint32_t v = first >> 8; v <= last >> 8; ++v) head[v] = symbol;
        }
    }

    Tables() {
        size_t i = 0;
        for (int run = 0; run < kRuns; ++run)
            for (int level = 1; level <= kLevelsPerRun[run]; ++level)
                add(kCodes[i++], {AcSymbol::RunLevel, 0, uint8_t(run), uint8_t(level)});
        static_assert(sizeof(kCodes) / sizeof(kCodes[0]) == 111, "111 Lauf/Wert-Codes");
        add(kEndOfBlock, {AcSymbol::EndOfBlock, 0, 0, 0});
        add(kEscape, {AcSymbol::Escape, 0, 0, 0});
    }
};

}  // namespace

AcSymbol read_ac_symbol(MadBitReader& bits) {
    static const Tables tables;  // wird beim ersten Bild gebaut, nur vom Dekodierfaden
    const uint32_t v = bits.peek(16);
    const AcSymbol s = v < 0x400 ? tables.tail[v] : tables.head[v >> 8];
    if (s.kind != AcSymbol::Invalid) bits.skip(s.bits);
    return s;
}

}  // namespace nfsu::media
