#pragma once
// Brücke zwischen Karriere und Rennsimulation (Career::StartRaceFromEvent 0x4b5df0 und die Ergebniszeilen des
// Rennobjekts). Spiel und Durchlauf-Test bauen Rennen über dieselben Funktionen.
#include <array>
#include <string>
#include <vector>

#include "game/career_run.h"
#include "game/race_simulation.h"

namespace nfsu {

// Gegner eines Events: Time-Trial fährt allein, Drift hat drei Wertungsgegner (0x4b5df0, ids 100..102), sonst
// die Gegnerzeilen +0xd4 (Anzahl +0x128).
int career_opponent_count(const CareerEvent& event);

// Teilnehmer: Spieler (id 0) und Gegner (id 100 + k) mit Namen aus der Gegnerzeile. opponent_cars: je Gegner ein
// CarTypeInfo-Name.
std::vector<CareerEntrant> career_entrants(const CareerEvent& event, const std::string& player_car,
                                           const std::vector<std::string>& opponent_cars);

// Rennen der laufenden Etappe: Strecke, Runden, Richtung, Rennart, Autos, Leistungsstufen, Schwierigkeit.
RaceSetup career_race_setup(const CareerRun& run, const std::array<int, 11>& levels);

// Ergebniszeilen aus dem Rennen: Platz nach Zieleinlauf, sonst nach Position. Teilnehmer k des Rennens ist
// Eintrag k der Teilnehmerliste.
std::vector<StageRow> career_stage_rows(const Race& race, const std::vector<CareerEntrant>& entrants);
// Drift: Platz nach der Punktewertung (Rangliste mit ids 0 und 100..102).
std::vector<StageRow> career_drift_rows(const std::vector<DriftScore>& board, const RacerStatus& player);
// Je nach Rennart eine der beiden.
std::vector<StageRow> career_stage_rows(const RaceSimulation& sim, const CareerRun& run);

}  // namespace nfsu
