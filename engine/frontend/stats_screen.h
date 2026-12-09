#pragma once
// MU_UG_StatsScreen.fng, STATISTICS (StatsScreen 0x4ea210): fünf Seiten CIRCUIT, SPRINT, DRAG, DRIFT und GLOBAL mit
// Zeilen STATSTYPE_DATA_nn (Beschriftung) und STATS_DATA_nn (Wert). Zeilen je Seite wie 0x4ea6b0..0x4ea98b; die Zähler
// kommen aus game/race_stats.h.
#include <string>

#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "game/race_stats.h"

namespace nfsu::frontend {

class StatsScreen {
public:
    static constexpr int kPages = 5;
    static constexpr int kRows = 10;

    // Zähler und Sprache bleiben beim Aufrufer; miles: Strecke in Meilen statt Kilometern (0x4ea92f).
    void set_source(const RaceStats* stats, const LanguageTable* language, bool miles);
    void open(PackagePlayer& page);
    // Links und Rechts blättern; true, wenn die Seite wechselt.
    bool move(int dx, PackagePlayer& page);
    int page() const { return page_; }
    // Beschriftung und Wert einer Zeile 1..10, wie sie im Paket stehen (für Tests).
    static std::string label_text(const PackagePlayer& page, int row);
    static std::string value_text(const PackagePlayer& page, int row);

private:
    void show(PackagePlayer& page);

    const RaceStats* stats_ = nullptr;
    const LanguageTable* language_ = nullptr;
    bool miles_ = false;
    int page_ = 0;
};

}  // namespace nfsu::frontend
