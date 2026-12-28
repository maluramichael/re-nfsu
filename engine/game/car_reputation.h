#pragma once
// Rufsterne eines Autos (0 bis 5) aus seinen Optikteilen: CalculateRideReputationPoints 0x5a05b0 (Speed.exe 1.4).
// Welche Teile zählen, steht in der Tabelle 0x6ee3d8, die Punkte je Stufe in der Preisliste FrontB 0x34a01.
// Die Sterne sind der Faktor der Style-Punkte (0x496f00) und die Bedingung der Turniere (Event +0x18, 0x4c5f20).
// Belege in docs/module-garage.md "Rufsterne".
#include <vector>

#include "assets/car_parts.h"
#include "assets/track_data.h"
#include "game/car_customization.h"

namespace nfsu {

// Punkte S des Autos und die Summen, an denen sich die Sterne messen: alle gezählten Teile der Stufe 1, 2, 3.
struct ReputationPoints {
    int score = 0;
    int a = 0, b = 0, c = 0;
};

// Installed parts against the price list. A slot without a choice holds the stock part: no points, but for the paint.
ReputationPoints reputation_points(const CarPartDatabase& parts, const std::vector<UpgradePrice>& prices,
                                   const CarPartChoices& choices);
// Unter A zählt S linear von 0 bis 2 Sterne, von A bis B bis 4, darüber bis 5. Mehr als 5 gibt es nicht.
float reputation_stars(const ReputationPoints& points);

inline float car_reputation(const CarPartDatabase& parts, const std::vector<UpgradePrice>& prices,
                            const CarPartChoices& choices) {
    return reputation_stars(reputation_points(parts, prices, choices));
}

// Optikstufen der Magazine MAGAZINE_TASK_5..8 (0x51b060): Bit n-1 gesetzt, wenn die Teile Stufe n erfüllen.
unsigned visual_magazines(const CarPartDatabase& parts, const CarPartChoices& choices);

}  // namespace nfsu
