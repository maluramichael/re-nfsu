#include "game/magazines.h"

#include <string>

#include "core/hash.h"

namespace nfsu {
namespace {

// Die Sprachschlüssel sind Hashes mit gemeinsamem Anfang und angehängter Nummer ab 1. Der Wortlaut des Anfangs ist
// unbekannt, sein Hash folgt aus dem Schlüssel der Nummer 1 (33 * 0x3E0F83E1 = 1 modulo 2^32).
uint32_t numbered_key(uint32_t first_key, int number) {
    return string_hash(std::to_string(number), (first_key - '1') * 0x3E0F83E1u);
}

bool is_race(int slot) {
    return slot < kMagazineRaceSlots;
}
int number_of(int slot) {
    return is_race(slot) ? slot + 1 : slot - kMagazineRaceSlots + 1;
}

}  // namespace

int magazine_slot(uint32_t hash) {
    for (int slot = 0; slot < kMagazineSlots; ++slot) {
        const std::string name = is_race(slot) ? "MAGAZINE_RACE_" : "MAGAZINE_TASK_";
        if (string_hash(name + std::to_string(number_of(slot))) == hash) return slot;
    }
    return -1;
}

uint32_t magazine_name_key(int slot) {
    constexpr uint32_t kRace1 = 0x8ecb3336, kTask1 = 0x937e640e;
    // Im Original vertauscht: RACE_3 und TASK_13 tragen den Namen des jeweils anderen.
    if (slot == 2) return numbered_key(kTask1, 13);
    if (slot == kMagazineRaceSlots + 12) return numbered_key(kRace1, 3);
    return numbered_key(is_race(slot) ? kRace1 : kTask1, number_of(slot));
}

uint32_t magazine_blurb_key(int slot) {
    return numbered_key(is_race(slot) ? 0x38208033 : 0x3cd3b10b, number_of(slot));
}

}  // namespace nfsu
