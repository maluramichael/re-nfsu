// Karriere (game/career.h): Freischaltfolge gegen das Orakel, Geld, Spielstand, Modus-Umrechnung.
#include <set>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/career.h"

using namespace nfsu;
using nfsu::test::check;

namespace {
std::string ids(const std::vector<uint32_t>& v) {
    std::string s;
    for (uint32_t i : v) s += (s.empty() ? "" : ",") + std::to_string(i);
    return s;
}
}  // namespace

// Orakel (Caliko06 census/career_oracle.json, Schwierigkeit 1, immer die kleinste offene id gewinnen):
// 0 -> {1..5}, nach 5 -> 6, 6 -> 7, 7 -> 8, 8 -> 9, 9 -> {10..13}; 113 Siege; 207250 Preisgeld insgesamt.
NFSU_TEST_DATA(career_oracle_run) {
    Career c(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
    c.new_game("GOLF", 1);
    check(c.status(0) == EventStatus::Won && c.cash() == c.event(0)->purse[1],
          "neue Karriere: Event 0 gewonnen, sein Preisgeld");
    c.refresh_open_events();
    check(ids(c.open_events()) == "1,2,3,4,5", "nach Event 0 offen: " + ids(c.open_events()));

    std::vector<std::string> after;  // offene Liste nach jedem Sieg
    std::vector<uint32_t> order;
    for (int guard = 0; guard < 200; ++guard) {
        c.refresh_open_events();
        if (c.open_events().empty()) break;
        const uint32_t id = c.open_events().front();
        c.start_event(id);
        check(c.status(id) == EventStatus::Started, "Start setzt Status 3");
        c.win_event(id, 1);
        order.push_back(id);
        c.refresh_open_events();
        after.push_back(ids(c.open_events()));
    }
    check(order.size() >= 9 && after[4] == "6" && after[5] == "7" && after[6] == "8" && after[7] == "9" &&
              after[8] == "10,11,12,13",
          "Folge: nach 5 -> 6, 6 -> 7, 7 -> 8, 8 -> 9, 9 -> 10..13");
    check(order.size() + 1 == 113, std::to_string(order.size() + 1) + " Siege insgesamt (Orakel 113)");
    check(c.finished(), "Finale 113 gewonnen, Karriere durchgespielt");
    check(c.earned() == 207250, "Preisgeld insgesamt " + std::to_string(int(c.earned())) + " (Orakel 207250)");
    bool no_cash_events = true;
    for (uint32_t id : order) no_cash_events = no_cash_events && c.event(id)->kind != 8;
    check(no_cash_events, "Safety Races (kind 8) öffnen in M1 nicht");
}

NFSU_TEST_DATA(career_rules_and_save) {
    Career c(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
    c.new_game("GOLF", 2);
    c.refresh_open_events();
    c.start_event(1);
    c.quit_event(1);
    check(c.status(1) == EventStatus::Lost && c.cash() == c.event(0)->purse[2], "Niederlage: Status 5, kein Geld");
    c.refresh_open_events();
    check(c.status(1) == EventStatus::Open, "verlorenes Event öffnet beim nächsten Kartenaufbau wieder");
    for (uint32_t id = 1; id <= 5; ++id) {
        c.start_event(id);
        c.win_event(id, 2);
    }
    check(c.status(6) == EventStatus::Locked, "Sieg öffnet nicht sofort (faul)");
    c.refresh_open_events();
    check(c.status(6) == EventStatus::Open, "Kartenaufbau öffnet Event 6");

    const std::string text = c.save();
    Career d(c.events());
    check(d.load(text) && d.cash() == c.cash() && d.car() == "GOLF" && d.difficulty() == 2 &&
              d.status(5) == EventStatus::Won && d.status(6) == EventStatus::Open && d.active(),
          "Spielstand rund: Geld, Auto, Schwierigkeit, Status");
    std::string broken = text;
    broken[broken.find("cash ") + 5] = '9';
    Career e(c.events());
    check(!e.load(broken) && !e.active(), "veränderter Spielstand: Prüfsumme lehnt ab");
    check(!e.load("nfsu-career 99\n"), "falsche Version abgelehnt");

    check(career_mode_to_race_mode(0) == 0 && career_mode_to_race_mode(1) == 5 && career_mode_to_race_mode(2) == 1 &&
              career_mode_to_race_mode(3) == 6 && career_mode_to_race_mode(5) == 2,
          "Rennart Karriere -> Engine: Circuit, Drag, Sprint, Drift, Knockout");
    check(career_mode_to_race_mode(4) == 1, "Time-Trial: Ersatz Sprint allein");
}
