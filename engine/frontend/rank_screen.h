#pragma once
// MU_UG_RankScreen.fng, "Underground Rankings" (UrlRankScreen 0x4e9ce0, Show 0x4e9e90, Tasten 0x4ea090): vier Seiten
// (Kategorien 0..3) mit zehn Plätzen aus der Fahrertabelle (assets/character_roster.h). Der Spieler steht auf dem
// Platz, den ihm der beste Sieg in der Kategorie bringt (Career::GetUrlRank); ohne Sieg fehlt er in der Liste.
#include <string>

#include "assets/character_roster.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"

namespace nfsu {
class Career;
}

namespace nfsu::frontend {

class RankScreen {
public:
    static constexpr int kPages = 4;
    // Textobjekt der Überschrift (FUN_00495f00), auch in MU_UG_StatsScreen.
    static constexpr uint32_t kTitleObject = 0xa9205bd8;

    // Karriere, Fahrertabelle und Sprache bleiben beim Aufrufer; Spielername wie im Profil.
    void set_source(const Career* career, const CharacterRoster* roster, const LanguageTable* language);
    void open(PackagePlayer& page, const std::string& player_name);
    // Links und Rechts blättern (0x4ea090); true, wenn die Seite wechselt.
    bool move(int dx, PackagePlayer& page);
    int page() const { return page_; }
    // Zeile 1..10 der Seite, wie sie im Paket steht (für Tests).
    static std::string row_text(const PackagePlayer& page, int row);

private:
    void show(PackagePlayer& page);

    const Career* career_ = nullptr;
    const CharacterRoster* roster_ = nullptr;
    const LanguageTable* language_ = nullptr;
    std::string player_name_;
    int page_ = 0;
};

}  // namespace nfsu::frontend
