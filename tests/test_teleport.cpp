// Teleporter for testers (docs/module-menu.md): the rows, the list from the game data and the career a jump runs on.
#include <algorithm>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "config/menu_entries.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/teleport.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST(teleport_menu_rows_and_setting) {
    const std::vector<const char*> events = {"1 circuit: A", "2 drag: B"}, tracks = {"1001 Circuit: A"};
    re::menu::Menu menu(teleporter_entries(events, tracks), internal_menu_hooks());
    menu.open();
    check(menu.tabs() == std::vector<std::string>{"Teleporter"} && menu.rows().size() == 6, "one tab, six rows");
    check(menu.shown(*menu.rows()[0]) == "As carried", "the jump keeps what the player has");
    menu.nav(re::menu::Nav::Down);
    menu.nav(re::menu::Nav::Left);
    check(menu.value("tp_event") == 1 && menu.shown(*menu.rows()[1]) == "2 drag: B", "events wrap around");
    check(internal_menu_label("tp_go_track") == "Start on the track", "labels of the rows");

    Settings s;
    check(!s.cheats, "no teleporter unless the player switches it on");
    parse_settings("cheats = 1\n", s);
    Settings again;
    parse_settings(format_settings(s), again);
    check(s.cheats && again.cheats, "cheats = 1 is read and written");
}

NFSU_TEST_DATA(teleport_lists_every_track_and_event) {
    const std::vector<frontend::TrackInfo> table =
        frontend::load_track_table(ChunkFile::load(path_join(game_dir, "Global\\GLOBALB.BUN")));
    const std::vector<TeleportTrack> tracks = teleport_tracks(table, game_dir);
    for (const frontend::TrackInfo& t : table) {
        TrackInfo race_file;
        race_file.id = static_cast<int16_t>(t.id);
        const bool listed =
            std::any_of(tracks.begin(), tracks.end(), [&](const TeleportTrack& p) { return p.id == t.id; });
        check(listed == file_exists(path_join(game_dir, race_file.trackb_path())),
              "track " + std::to_string(t.id) + " is listed exactly when its race file is there");
    }
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd\\FrontB.lzc"));
    for (const CareerEvent& e : load_career_events(frontb))
        check(!teleport_event_label(e, table).empty() && !e.stages.empty(), "event " + std::to_string(e.id));
}

NFSU_TEST_DATA(teleport_runs_on_a_copy_of_the_career) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd\\FrontB.lzc"));
    Career own(load_career_events(frontb), load_upgrade_prices(frontb));
    own.new_game("GOLF", 2, 1000);
    const std::string before = own.save();

    Career carried = teleport_career(own, TeleportKit::Carried, "MIATA", 500);
    check(carried.car() == "GOLF" && carried.levels() == own.levels(), "as carried: the player's car");
    const Career fresh = teleport_career(own, TeleportKit::NewGame, "MIATA", 500);
    check(fresh.car() == "MIATA" && fresh.difficulty() == 2, "as in a new game: the start car, same difficulty");
    const Career full = teleport_career(own, TeleportKit::Everything, "MIATA", 500);
    check(full.car() == "GOLF" && full.levels()[2] == kUpgradeLevels && full.upgrade_bought(8, 3), "everything");
    carried.win_event(1, 2);
    check(own.save() == before, "the player's career is unchanged");

    const Career none(load_career_events(frontb), load_upgrade_prices(frontb));
    check(teleport_career(none, TeleportKit::Carried, "MIATA", 500).car() == "MIATA", "no car yet: the start car");
}
