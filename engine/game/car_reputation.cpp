#include "game/car_reputation.h"

#include <algorithm>

namespace nfsu {
namespace {

constexpr float kMaxStars = 5.0f;  // 0x6cc954

// Speed.exe 1.4, 0x6ee3d8: 16 Zeilen {Preisart, Slot, Merker} bis zur Preisart -1. Merker Bit 0, 1, 2: die Zeile
// zählt in die Summe A, B, C. Bei Aufklebern und Vinyls nimmt der Code statt des Slots die eigenen Regeln unten.
struct ReputationRow {
    uint8_t price_row;
    uint8_t slot;
    uint8_t flags;
};
constexpr ReputationRow kRows[] = {
    {2, 15, 6}, {3, 17, 7}, {4, 115, 6},  {5, 10, 7},  {6, 13, 4}, {8, 11, 7}, {9, 1, 7}, {11, 2, 7},
    {12, 8, 7}, {13, 7, 6}, {14, 116, 7}, {10, 14, 4}, {15, 6, 7}, {0, 30, 7}, {1, 0, 7}, {7, 0, 7},
};
constexpr int kDecalRow = 1, kVinylRow = 7;
constexpr uint8_t kVinylType = 31;

// Stufe (CarPart +0x11) des gewählten Teils im Slot, 0 ohne Wahl.
int chosen_level(const CarPartDatabase& parts, const CarPartChoices& choices, uint8_t slot, uint8_t type) {
    const uint32_t hash = part_choice(choices, slot);
    if (!hash) return 0;
    for (const CarPart& p : parts.parts())
        if (p.slot == type && p.part_hash == hash) return p.level;
    return 0;
}

bool any_chosen(const CarPartChoices& choices, int first, int last) {
    for (int slot = first; slot <= last; ++slot)
        if (part_choice(choices, uint8_t(slot))) return true;
    return false;
}

int row_level(const CarPartDatabase& parts, const CarPartChoices& choices, const ReputationRow& row) {
    if (row.price_row == kVinylRow) {  // 0x5a065b: die höchste Stufe der vier Ebenen
        int level = 0;
        for (uint8_t slot = kVinylType; slot < kVinylType + 4; ++slot)
            level = std::max(level, chosen_level(parts, choices, slot, kVinylType));
        return level;
    }
    if (row.price_row == kDecalRow) {  // 0x5a06e6: nach dem Platz, nicht nach dem Aufkleber
        if (any_chosen(choices, 0x3b, 0x40)) return 3;
        if (any_chosen(choices, 0x53, 0x70)) return 2;
        return any_chosen(choices, 0x43, 0x50) ? 1 : 0;
    }
    return chosen_level(parts, choices, row.slot, row.slot);
}

}  // namespace

ReputationPoints reputation_points(const CarPartDatabase& parts, const std::vector<UpgradePrice>& prices,
                                   const CarPartChoices& choices) {
    ReputationPoints out;
    for (const ReputationRow& row : kRows) {
        const uint32_t category = row.price_row;
        const auto price =
            std::find_if(prices.begin(), prices.end(), [&](const UpgradePrice& p) { return p.category == category; });
        if (price == prices.end()) continue;
        if (row.flags & 1) out.a += price->points[0];
        if (row.flags & 2) out.b += price->points[1];
        if (row.flags & 4) out.c += price->points[2];
        const int level = row_level(parts, choices, row);
        if (level >= 1 && level <= 4) out.score += price->points[level - 1];
    }
    return out;
}

float reputation_stars(const ReputationPoints& p) {
    if (p.a <= 0 || p.b <= p.a || p.c <= p.b) return 0;  // ohne Preisliste (eigene Absicherung)
    const float s = float(p.score), a = float(p.a), b = float(p.b), c = float(p.c);
    const float stars = s < a ? s / a * 2.0f : s < b ? ((s - a) / (b - a) + 1.0f) * 2.0f : (s - b) / (c - b) + 4.0f;
    return std::min(stars, kMaxStars);
}

}  // namespace nfsu
