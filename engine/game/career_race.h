#pragma once
// Brücke zwischen Karriere und Rennsimulation (Career::StartRaceFromEvent 0x4b5df0 und die Ergebniszeilen des
// Rennobjekts). Spiel und Durchlauf-Test bauen Rennen über dieselben Funktionen.
#include <array>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "game/career_run.h"
#include "game/race_simulation.h"

namespace nfsu {

// Gegner eines Events: die Gegnerzeilen +0xd4 (Anzahl +0x128; Drift-Events haben drei Wertungsgegner), Time-Trial
// fährt allein.
int career_opponent_count(const CareerEvent& event);

// Teilnehmer: Spieler (id 0) und Gegner (id 100 + k) mit Namen und Auto aus der Gegnerzeile: der Preset-Hash +0xc
// wählt eine Zeile aus 0x30220 (0x4b4040). Ein unbekannter Hash gäbe im Original ein Zufallsauto (kommt in den
// Daten nicht vor), hier das Auto des Spielers. player_name: Name des Profils (im Original der Fahrername,
// DriverInfo mit dem Namen aus 0x7588c4), ohne Profil "Player".
std::vector<CareerEntrant> career_entrants(const CareerEvent& event, const std::string& player_car,
                                           const std::vector<CarPreset>& presets,
                                           const std::string& player_name = "Player");

// Several tracks in a row of the quick race. The original runs them as a tournament (0x4b52a0, object [0x777ccc]), so
// points and pages are those of a career tournament.
CareerRun quick_race_series(const std::vector<QuickRaceStage>& stages, int difficulty, const CareerEntrant& player,
                            const std::vector<std::string>& opponent_cars);

// Rennen der laufenden Etappe: Strecke, Runden, Richtung, Rennart, Autos, Leistungsstufen, Schwierigkeit, je Gegner
// das Können und die Gummiband-Stärke des Events.
// junkman: the unique parts of the player (Career::junkman). Every car of the race gets levels and unique parts of the
// player (0x57f75d copies both).
RaceSetup career_race_setup(const CareerRun& run, const std::array<int, 11>& levels,
                            const std::array<bool, 11>& junkman = {});

// Ergebniszeilen aus dem Rennen: Platz nach Zieleinlauf, sonst nach Position. Teilnehmer k des Rennens ist
// Eintrag k der Teilnehmerliste.
std::vector<StageRow> career_stage_rows(const Race& race, const std::vector<CareerEntrant>& entrants);
// Drift: Platz nach der Punktewertung (Rangliste mit ids 0 und 100..102).
std::vector<StageRow> career_drift_rows(const std::vector<DriftScore>& board, const RacerStatus& player);
// Je nach Rennart eine der beiden.
std::vector<StageRow> career_stage_rows(const RaceSimulation& sim, const CareerRun& run);

// Hat der Spieler diese Etappe gewonnen (Time-Trial: im Ziel unter dem Limit, sonst Erster)?
bool career_stage_won(const CareerRun& run, const std::vector<StageRow>& rows);

}  // namespace nfsu
