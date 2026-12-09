// Rangliste "Underground Rankings" (MU_UG_RankScreen.fng): Fahrertabelle aus FrontB.lzc, Plätze aus den
// Karriere-Events.
#include <string>

#include "assets/character_roster.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/front_end_flow.h"
#include "frontend/rank_screen.h"
#include "game/career.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {
Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

void win(Career& c, uint32_t id) {
    c.start_event(id);
    c.win_event(id, 1);
}
}  // namespace

NFSU_TEST_DATA(rank_roster_and_places) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const CharacterRoster roster = CharacterRoster::load(frontb);
    check(!roster.empty() && roster.name(0) == "eddie" && roster.name(1) == "carl" && roster.name(3) == "bopper",
          "Fahrertabelle: eddie, carl, nesto, bopper");
    // Zeile von Event 0: Kategorie 0 steht ab +4 und beginnt mit 00 01 02 03 (Speicherabbild, 0x734414).
    const std::array<uint8_t, kRankRows> first = roster.ranking(0, 0);
    check(first[0] == 0 && first[1] == 1 && first[2] == 2 && first[9] == 9, "Event 0, Kategorie 0: Fahrer 0..9");

    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    check(c.last_won_event() == 0, "nur Event 0 gewonnen");
    bool any_rank_event = false;
    for (const CareerEvent& e : c.events()) {
        if (e.kind != 6) continue;
        any_rank_event = true;
        check(e.url_category >= 0 && e.url_category < kRankCategories && e.url_rank > 0 && e.url_rank <= 10,
              "Rangliste-Event: Kategorie 0..3, Platz 1..10");
    }
    check(any_rank_event, "es gibt Events der Art 6");
    for (int cat = 0; cat < kRankCategories; ++cat) check(c.url_rank(cat) == -1, "ohne Sieg kein Rang");
    for (const CareerEvent& e : c.events())
        if (e.kind == 6 && e.id < 20) win(c, e.id);
    int ranked = 0;
    for (int cat = 0; cat < kRankCategories; ++cat) ranked += c.url_rank(cat) > 0;
    check(ranked > 0, "ein Sieg der Art 6 setzt einen Rang");
    for (uint32_t id = 1; id <= 113; ++id)
        if (c.event(id) && c.event(id)->kind != 6) win(c, id);
    check(c.last_won_event() == 0x70, "nach dem Finale gilt die Zeile von 0x70 (0x5a287e)");
}

NFSU_TEST_DATA(rank_screen_pages) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    flow.set_career(&c);
    flow.open_underground_menu();
    flow.update(500);
    // Ohne Sieg der Art 6 steht der Spieler nicht in der Liste, dafür unter ihr als "unranked".
    flow.press(MenuKey::Down);
    for (int i = 0; i < 6 && flow.player().focus() != flow.player().package().find_object(feng_hash("UGRanking")); ++i)
        flow.press(MenuKey::Down);
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgRank, "RANKINGS öffnet MU_UG_RankScreen");
    const PackagePlayer& page = flow.player();
    check(!RankScreen::row_text(page, 1).empty() && RankScreen::row_text(page, 10) != RankScreen::row_text(page, 1),
          "zehn Zeilen mit Fahrernamen");
    check(flow.rank().page() == 0, "erste Seite");
    flow.press(MenuKey::Left);
    check(flow.rank().page() == 0, "links der ersten Seite bleibt");
    for (int i = 0; i < 5; ++i) flow.press(MenuKey::Right);
    check(flow.rank().page() == RankScreen::kPages - 1, "vier Seiten, rechts am Ende bleibt");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgMenu, "zurück in den Knotenpunkt");
}
