#pragma once

namespace nfsu::frontend {

// Upgrade_1..9 in MU_PerformanceStats.fng und ihr Pfad in UpgradeSpec (Caliko06 tuning.md Abschnitt 1: 0 Gewicht,
// 1 Fahrwerk, 2 Motor, 3 Turbo, 4 Nitro, 5 ECU, 6 Getriebe, 7 Reifen, 8 Bremsen). Spoiler und Bodeneffekt (9, 10)
// sind im Spiel optische Teile und hier nicht wählbar.
constexpr int kTuningPath[9] = {2, 6, 7, 5, 3, 8, 0, 1, 4};

}  // namespace nfsu::frontend
