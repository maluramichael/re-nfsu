#pragma once
// Optik der Autos: die gewählten Teile je Slot, wie das Spiel sie im FECarConfig hält (+0x10 Slots, +0x100
// Namenshashes; Caliko06 docs/re/garage.md Abschnitt 4). Reine Daten ohne Grafik, Teil des Karrierestands.
// Ein Slot ohne Eintrag heißt Serie. Der Wert ist der Teilhash (CarPart +8), bei Vinyls das Attribut TEXTURE_NAME
// (assets/car_livery.h); scene/car_model.h nimmt die Liste als CarOptions::parts.
#include <array>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <set>
#include <string>

#include "assets/car_livery.h"

namespace nfsu {

uint32_t part_choice(const CarPartChoices& choices, uint8_t slot);  // 0 = Serie
// hash 0 nimmt den Eintrag weg (zurück auf Serie).
void set_part_choice(CarPartChoices& choices, uint8_t slot, uint32_t hash);

// Teileliste als ein Wort für den Spielstand ("slot:hex,slot:hex", leer: "-") und zurück; false bei allem anderen.
std::string part_list(const CarPartChoices& choices);
bool parse_part_list(const std::string& text, CarPartChoices& out);

// One of the ten saved custom cars (PRESET_SLOT_%d of CustomizationDB, 0x758c28): the car model, its parts and the
// performance levels that belong to that car. Restoring a preset puts all of them back.
struct CarPresetRecord {
    std::string car;
    CarPartChoices parts;
    std::array<uint8_t, 11> levels{};
    int turbo_brand = 0;
    bool empty() const { return car.empty(); }
};

constexpr int kPresetSlots = 10;  // PRESET_SLOT_0..9, 0x758c28

struct Garage {
    CarPartChoices career;                        // Karriereauto
    std::map<std::string, CarPartChoices> rides;  // CUSTOMIZE RIDE je CarTypeInfo-Name (Schnellrennen)
    // Performance levels of every car of CUSTOMIZE RIDE (0x5047db: each car keeps its own).
    std::map<std::string, std::array<uint8_t, 11>> ride_levels;
    std::array<CarPresetRecord, kPresetSlots> presets{};
    // Brand of the turbo of a car in CUSTOMIZE RIDE, NN of the text BRAND_NN (Speed.exe 1.4, car record + 0xc).
    std::map<std::string, int> turbo_brands;
    std::set<uint64_t> owned;  // in der Karriere gekaufte Teile, siehe owned_key
    // Brands (CarPart::brand_hash) of everything bought in the career: their decals are open, for the cars of CUSTOMIZE
    // RIDE as well (Speed.exe 1.4, [career + 0x1260], game/decal_brands.h). Selling the car keeps them.
    std::set<uint32_t> brands;
    // Gekaufte Farbstufen 2 und 3 (Karriere +0x1370, +0x1371; 0x4d8420): gelten für Lack, Teile- und Vinylfarben.
    uint8_t paint_levels = 0;  // Bit 0: Stufe 2, Bit 1: Stufe 3

    static uint64_t owned_key(uint8_t slot, uint32_t hash) { return uint64_t(slot) << 32 | hash; }
    bool paint_level_bought(int level) const { return level < 2 || (paint_levels & (1 << (level - 2))) != 0; }
    void buy_paint_level(int level) {
        if (level == 2 || level == 3) paint_levels = uint8_t(paint_levels | (1 << (level - 2)));
    }
    bool empty() const;
    void new_career();  // Karriereauto, Gekauftes, Marken und Farbstufen weg, die Autos aus CUSTOMIZE RIDE bleiben

    // Zeilen für den Spielstand: "parts <liste>", "owned <liste>", "paintlevels <bits>", "ride <Auto> <liste>",
    // Liste = slot:hex,...; "brands hex,hex", missing in saves before NFS-6981, "rideturbobrand <car> <number>",
    // missing in saves before NFS-7650, "ridelevels <car> <11 Stufen>", missing in older saves, and
    // "preset <slot> <car> <liste> <11 Stufen> <brand>", missing in saves before NFS-7651; the older preset line
    // "preset <slot> <car> <brand> <liste>" is still read.
    std::string save() const;
    // Eine Zeile mit diesem Schlüssel lesen. known = false: nicht zuständig. Rückgabe false: Zeile kaputt.
    bool load_line(const std::string& key, std::istream& in, bool& known);
};

}  // namespace nfsu
