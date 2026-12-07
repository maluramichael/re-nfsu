#pragma once
// Optik der Autos: die gewählten Teile je Slot, wie das Spiel sie im FECarConfig hält (+0x10 Slots, +0x100
// Namenshashes; Caliko06 docs/re/garage.md Abschnitt 4). Reine Daten ohne Grafik, Teil des Karrierestands.
// Ein Slot ohne Eintrag heißt Serie. Der Wert ist der Teilhash (CarPart +8), bei Vinyls das Attribut TEXTURE_NAME
// (assets/car_livery.h); scene/car_model.h nimmt die Liste als CarOptions::parts.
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

struct Garage {
    CarPartChoices career;                        // Karriereauto
    std::map<std::string, CarPartChoices> rides;  // CUSTOMIZE RIDE je CarTypeInfo-Name (Schnellrennen)
    std::set<uint64_t> owned;                     // in der Karriere gekaufte Teile, siehe owned_key

    static uint64_t owned_key(uint8_t slot, uint32_t hash) { return uint64_t(slot) << 32 | hash; }
    bool empty() const;
    void new_career();  // Karriereauto und Gekauftes weg, die Autos aus CUSTOMIZE RIDE bleiben

    // Zeilen für den Spielstand: "parts <liste>", "owned <liste>", "ride <Auto> <liste>", Liste = slot:hex,...
    std::string save() const;
    // Eine Zeile mit diesem Schlüssel lesen. known = false: nicht zuständig. Rückgabe false: Zeile kaputt.
    bool load_line(const std::string& key, std::istream& in, bool& known);
};

}  // namespace nfsu
