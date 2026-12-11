#pragma once
// Die 27 Magazine der Karriere. Plätze nach der Tabelle 0x744aa0 (gefüllt ab 0x68eca0, gelesen 0x5a0b60):
// MAGAZINE_RACE_n liegt auf Platz n-1 (Belohnung Art 1 eines Events), MAGAZINE_TASK_n auf Platz 10+n.
#include <cstdint>

#include "assets/track_data.h"

namespace nfsu {

constexpr int kMagazineRaceSlots = 11;
constexpr int kMagazineSlots = 27;

int magazine_slot(uint32_t hash);  // Platz zum Belohnungswert eines Events, -1: kein Magazin
// Sprachschlüssel von Name und Kurztext eines Platzes (Screen MagazineGiveth 0x4c90c0, 0x6fa120 und 0x6fa0b0).
uint32_t magazine_name_key(int slot);
uint32_t magazine_blurb_key(int slot);

// Streckenrekord eines Rennens, MAGAZINE_TASK_9..12 (Drag, Rundkurs, Drift, Sprint; 0x51b8d0, 0x51ba00): nur auf
// schwer (Schwierigkeit 2), -1 ohne Rekord.
struct RaceRecordInput {
    bool reverse = false;
    int difficulty = 1;
    double best_lap = 0;  // Sekunden, 0 = keine
    int drift_points = 0;
    int laps = 0;  // beendete Runden
};
int record_magazine_slot(const TrackInfo& track, const RaceRecordInput& race);

}  // namespace nfsu
