#include "frontend/rank_screen.h"

#include <cstdio>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
// Überschrift je Seite (Tabelle 0x6fa18c) und das Textobjekt, das FUN_00495f00 setzt.
constexpr uint32_t kTitleLabels[RankScreen::kPages] = {0xecf60094, 0xcfe84681, 0xd61474ff, 0x98a3371a};
constexpr uint32_t kTitleObject = 0xa9205bd8;

std::string numbered(const char* prefix, int row) {
    char name[32];
    std::snprintf(name, sizeof(name), "%s_%02d", prefix, row);
    return name;
}
}  // namespace

void RankScreen::set_source(const Career* career, const CharacterRoster* roster, const LanguageTable* language) {
    career_ = career;
    roster_ = roster;
    language_ = language;
}

void RankScreen::open(PackagePlayer& page, const std::string& player_name) {
    player_name_ = player_name;
    page_ = 0;
    show(page);
}

bool RankScreen::move(int dx, PackagePlayer& page) {
    const int next = page_ + dx < 0 ? 0 : (page_ + dx >= kPages ? kPages - 1 : page_ + dx);
    if (next == page_) return false;
    page_ = next;
    show(page);
    return true;
}

std::string RankScreen::row_text(const PackagePlayer& page, int row) {
    const int o = find_named(page, numbered("PLAYERNAME_DATA", row));
    return o < 0 ? std::string() : to_utf8(page.state(size_t(o)).text);
}

void RankScreen::show(PackagePlayer& page) {
    // Pfeile: links auf der ersten, rechts auf der letzten Seite aus (0x4ea0c4..0x4ea0f6).
    show_named(page, "mouse_over_l", page_ != 0);
    show_named(page, "mouse_over_r", page_ != kPages - 1);
    const int title = page.package().find_object(kTitleObject);
    if (title >= 0) page.set_label(title, kTitleLabels[page_]);
    if (!career_ || !roster_) return;
    const int last = career_->last_won_event();
    const int mine = career_->url_rank(page_);
    const std::array<uint8_t, kRankRows> racers = roster_->ranking(last < 0 ? 0 : size_t(last), page_);
    for (int row = 1; row <= kRankRows; ++row) {
        char rank[8];
        std::snprintf(rank, sizeof(rank), "%2d", row);
        set_named_text(page, numbered("RANK_DATA", row), std::string(rank));
        // Platz 1 steht in der Datei zuletzt (0x4e9f42: Zeiger läuft von +9 abwärts).
        const std::string name = row == mine ? player_name_ : roster_->name(racers[size_t(kRankRows - row)]);
        set_named_text(page, numbered("PLAYERNAME_DATA", row), name);
    }
    // Ohne Sieg in der Kategorie zeigt das Paket unter der Liste die Zeile "unranked" mit dem Spielernamen (0x4e9f8d).
    show_named(page, "UNRANKED_GROUP", mine < 0);
    if (mine < 0) set_named_text(page, "PlayerName_DATA_11", player_name_);
}

}  // namespace nfsu::frontend
