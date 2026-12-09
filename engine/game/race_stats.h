#pragma once
// Statistik des Profils (MU_UG_StatsScreen, StatsScreen 0x4ea210): je Rennart Starts, Siege und Style-Punkte, dazu
// Totalschäden (Drag), Strecke und die Summen der Seite GLOBAL. Die Zähler liegen im Original bei 0x7681a8..0x768204;
// wer sie schreibt, ist offen (kein absoluter Zugriff außer der Anzeige), gezählt wird hier nach den Beschriftungen
// ("Total Circuit Starts:" usw.) einmal je beendetem Rennen.
#include <array>
#include <cstdint>
#include <iosfwd>

namespace nfsu {

class RaceSimulation;

enum class StatsKind { Circuit = 0, Sprint = 1, Drag = 2, Drift = 3 };
enum class Outcome { Lost, Won };
constexpr int kStatsKinds = 4;

struct KindStats {
    int starts = 0;
    int wins = 0;
    int style = 0;
};

struct RaceStats {
    std::array<KindStats, kStatsKinds> kind{};
    int totaled = 0;   // Drag, Totalschaden des Spielers (Seite DRAG, "Times Totaled:")
    float meters = 0;  // gefahrene Strecke des Spielers
    // Rennen eintragen: Art, Sieg, Style-Punkte des Rennens (nach Ruf).
    void record(StatsKind k, Outcome outcome, int style_points);
    // Ein beendetes Rennen aus der Simulation: Art, Sieg des Spielers, Totalschaden, Strecke.
    void record_race(const RaceSimulation& sim, int style_points);
    // Zähler eines anderen Stands dazuzählen.
    void add(const RaceStats& other);
    int starts() const;
    int wins() const;
    int losses() const { return starts() - wins(); }
    // "Overall Win Percentage:" wins / starts * 100, abgeschnitten (0x4ea8e1..0x4ea911), 0 ohne Starts.
    int win_percent() const;
    // Eine Textzeile "stats s w p ... totaled meters" für den Karrierestand.
    void write(std::ostream& out) const;
    void read(std::istream& in);
};

}  // namespace nfsu
