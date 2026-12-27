#pragma once
// Leistungsteile der Karriere (Garage, Eintrag Performance). Das Original führt über
// MU_GaragePerformanceTuner -> Marke -> Kauf mit Rückfrage; hier eine Übersicht auf
// MU_PerformanceStats.fng (eigene Darstellung): hoch/runter Pfad, links/rechts Stufe, Annehmen kauft oder baut ein.
// Regeln und Preise aus game/career.h (0x5a1550, 0x5a25a0, 0x34a01).
#include <array>
#include <string>

#include "frontend/feng_player.h"
#include "frontend/language.h"

namespace nfsu {
class Career;
}

namespace nfsu::frontend {

class CareerShop {
public:
    // garage: GarageMain.fng, dessen Namensschild das Bargeld zeigt.
    void open(Career& career, PackagePlayer& player, PackagePlayer* garage, const LanguageTable& language);
    void move_row(int step);    // Pfad wählen
    void move_level(int step);  // Stufe 0..3 ansehen
    void look_at(int row, int level);
    int row() const { return row_; }
    // Gewählte Stufe kaufen oder einbauen; true, wenn sich die Karriere geändert hat.
    bool accept();
    void show(PackagePlayer& player, PackagePlayer* garage);

    int path() const;  // UpgradeSpec-Pfad der gewählten Zeile
    int level() const { return level_; }

private:
    // What the header says about the chosen level: the result of the last Accept, else locked, installed, owned or the
    // price.
    std::u16string level_state() const;

    Career* career_ = nullptr;
    int row_ = 0;
    int level_ = 0;
    std::array<std::u16string, 9> labels_{};  // Pfadnamen aus dem Paket (Upgrade_N)
    std::u16string note_;                     // Ergebnis des letzten Annehmens
    std::u16string installed_, stock_;        // from the language table of the game
};

}  // namespace nfsu::frontend
