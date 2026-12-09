// STATISTICS (MU_UG_StatsScreen.fng): Zähler im Karrierestand, fünf Seiten.
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/front_end_flow.h"
#include "frontend/stats_screen.h"
#include "game/career.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {
Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}
}  // namespace

NFSU_TEST_DATA(stats_counters_and_save) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    RaceStats& s = c.stats();
    check(s.starts() == 0 && s.win_percent() == 0, "leer: keine Starts, 0 Prozent");
    s.record(StatsKind::Circuit, Outcome::Won, 120);
    s.record(StatsKind::Circuit, Outcome::Lost, 40);
    s.record(StatsKind::Drag, Outcome::Won, 10);
    s.record(StatsKind::Drift, Outcome::Lost, -5);
    s.totaled = 2;
    s.meters = 12345;
    check(s.starts() == 4 && s.wins() == 2 && s.losses() == 2 && s.win_percent() == 50, "Summen und Prozent");
    check(s.kind[0].style == 160 && s.kind[3].style == 0, "Style-Punkte je Art, nie negativ");
    Career d = load_career(game_dir);
    check(d.load(c.save()), "Stand mit Statistik lädt");
    check(d.stats().starts() == 4 && d.stats().totaled == 2 && int(d.stats().meters) == 12345 &&
              d.stats().kind[0].wins == 1,
          "Statistik bleibt im Stand");
    c.reset();
    check(c.stats().starts() == 0, "reset leert die Statistik");
}

NFSU_TEST_DATA(stats_screen_pages) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    c.stats().record(StatsKind::Circuit, Outcome::Won, 300);
    c.stats().record(StatsKind::Drag, Outcome::Lost, 0);
    c.stats().totaled = 1;
    c.stats().meters = 5000;
    flow.set_career(&c);
    flow.open_underground_menu();
    flow.update(500);
    const int stats_button = flow.player().package().find_object(feng_hash("STATISTICS"));
    for (int i = 0; i < 8 && flow.player().focus() != stats_button; ++i) flow.press(MenuKey::Down);
    check(flow.player().focus() == stats_button, "STATISTICS im Knotenpunkt anwählbar");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgStats, "STATISTICS öffnet MU_UG_StatsScreen");
    const PackagePlayer& page = flow.player();
    check(StatsScreen::label_text(page, 1) == "Total Circuit Starts:" && StatsScreen::value_text(page, 1) == "1",
          "Seite CIRCUIT: Starts");
    check(StatsScreen::value_text(page, 3) == "300" && StatsScreen::label_text(page, 4).empty(),
          "drei Zeilen, Style-Punkte 300");
    flow.press(MenuKey::Right);
    flow.press(MenuKey::Right);
    check(flow.stats().page() == 2 && StatsScreen::label_text(page, 4) == "Times Totaled:" &&
              StatsScreen::value_text(page, 4) == "1",
          "Seite DRAG: vier Zeilen mit Totalschäden");
    flow.press(MenuKey::Right);
    flow.press(MenuKey::Right);
    check(flow.stats().page() == 4 && StatsScreen::value_text(page, 1) == "2" &&
              StatsScreen::value_text(page, 2) == "1" && StatsScreen::value_text(page, 3) == "1" &&
              StatsScreen::value_text(page, 4) == "50",
          "Seite GLOBAL: Starts, Siege, Niederlagen, 50 Prozent");
    check(StatsScreen::value_text(page, 5) == "5.00", "5000 m = 5.00 km");
    flow.press(MenuKey::Right);
    check(flow.stats().page() == 4, "rechts am Ende bleibt");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgMenu, "zurück in den Knotenpunkt");
}
