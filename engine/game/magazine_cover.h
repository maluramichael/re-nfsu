#pragma once
// Zufallswahl der Titelseite eines Magazins (Original 0x51a8d0 mit 0x51c480): Platz, Variante, danach je eine
// Wahl aus den fünf Listen der Variante. Alle Zufälle kommen aus dem Spielzufall (core/xorshift.h).
#include <cstdint>
#include <optional>
#include <string>

#include "assets/car_livery.h"
#include "assets/magazine_cover_data.h"

namespace nfsu {

// Indizes in die Tabellen von MagazineCoverData. model -1: kein Modellfoto auf der Titelseite.
struct CoverChoice {
    int name = -1;  // Position des Platznamens in `names`, -1 unbekannt
    int variant = -1;
    int masthead = 0;
    int headline = 0;
    int model = -1;
    int background = 0;
    int pose = 0;
};

struct CoverRequest {
    uint32_t slot_name = 0;  // Hash des Platzes (Tabelle 7)
    int forced_variant = 0;  // 1 bis Anzahl-1 erzwingt diese Position unter den Varianten des Platzes (0x51c555)
};

// Texturhash des Vorschaubilds (MAG_ICONS_*) eines Platzes, 0 wenn unbekannt. Die Marke steht im Namen der ersten
// Variante des Platzes (Tabelle 6), so wie das Original sie je Platz fest verdrahtet (ab 0x691740).
uint32_t magazine_icon_texture(const MagazineCoverData& data, int slot);

// Titelseite eines gewonnenen Magazins, beim Vergeben festgehalten (0x5a0bd0, Auto 0x51ad30).
struct MagazineCover {
    CoverChoice choice;
    std::string car;  // CarTypeInfo-Name
    CarPartChoices parts;
};

// Leer: Platz unbekannt.
std::optional<CoverChoice> choose_cover(const MagazineCoverData& data, const CoverRequest& request, uint32_t& rng);

}  // namespace nfsu
