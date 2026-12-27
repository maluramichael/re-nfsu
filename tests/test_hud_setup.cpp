// OPTIONS, DISPLAY, Setup Player HUD (frontend/hud_setup_screen.h): which gauges the race shows. From the menu over the
// profile and a restart to the objects of the race display.
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/profiles.h"
#include "hud/hud.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;
using nfsu::test::TempFolder;

namespace {

void press(FrontEndFlow& flow, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) {
        flow.press(key);
        flow.update(150);
    }
}

std::string focused(const PackagePlayer& p) {
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
}

std::string text(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o < 0 ? std::string() : to_utf8(p.state(size_t(o)).text);
}

// The five values from top to bottom.
std::string values(const FrontEndFlow& flow) {
    std::string out;
    for (const char* n : {"GaugesData", "PositionData", "LapInfoData", "SplitTimeData", "ScoreData"})
        out += (out.empty() ? "" : ",") + text(flow.player(), n);
    return out;
}

int alpha(const FrontEndFlow& flow, const char* name) {
    return int(flow.player().world(find_named(flow.player(), name)).color[3]);
}

// From the main menu to OPTIONS, DISPLAY, Setup Player HUD.
void open_setup(FrontEndFlow& flow) {
    for (int i = 0; i < 8 && focused(flow.player()) != "Options"; ++i) press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    for (int i = 0; i < 9 && focused(flow.player()) != "Display"; ++i) press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    press(flow, MenuKey::Down, 2);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OptionsHud, "Setup Player HUD is open");
}

// One start of the program in a folder with profiles.
struct Start {
    Settings settings;
    Career career;
    Profiles profiles;
    FrontEndFlow flow;

    Start(const std::string& game_dir, const TempFolder& dir)
        : career([&] {
              const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
              return Career(load_career_events(frontb), load_upgrade_prices(frontb));
          }()),
          profiles(dir.path()),
          flow(FrontEndFlow::load(game_dir)) {
        profiles.set_ini_options(settings.options);
        flow.set_settings(&settings);
        flow.set_career(&career);
        flow.set_skip_prolog(true);
        flow.set_profiles(&profiles);
        flow.update(3000);
        press(flow, MenuKey::Accept);  // the profile in the list, or a new one
    }
};

}  // namespace

NFSU_TEST(hud_setup_options) {
    const GameOptions first;
    check(first.hud_gauges && first.hud_position && first.hud_lap_info && first.hud_score &&
              first.split_time == SplitTimeMode::RaceLeader,
          "at first everything is on, against the race leader (0x4a9dd0)");
    GameOptions o;
    for (const char* v : {"leader", "record", "best", "last", "off"})
        check(set_option(o, "hud_split_time", v) && option_value(o, "hud_split_time") == v, std::string("value ") + v);
    check(!set_option(o, "hud_split_time", "on") && o.split_time == SplitTimeMode::Off,
          "a wrong value changes nothing");
    check(step_split_time(SplitTimeMode::Off, 1) == SplitTimeMode::RaceLeader &&
              step_split_time(SplitTimeMode::RaceLeader, -1) == SplitTimeMode::Off,
          "both ends wrap");

    hud::HudState state;
    state.style = true;
    hud::HudSettings h;
    hud::apply_hud_options(first, h);
    const uint32_t all = hud::compute_hud_mask(state, h).lo;
    check((all & 0x20000u) && (all & 0x80u), "score and split time on");
    o.hud_score = false;
    hud::apply_hud_options(o, h);
    const uint32_t none = hud::compute_hud_mask(state, h).lo;
    check(!(none & 0x20000u) && !(none & 0x80u) && h.split_time == SplitTimeMode::Off, "score and split time off");
}

NFSU_TEST_DATA(hud_setup_screen) {
    const TempFolder dir("nfsu_test_hud_setup");
    {
        Start s(game_dir, dir);
        for (const char c : std::string("Max\r")) s.flow.type_char(c);
        open_setup(s.flow);
        const PackagePlayer& p = s.flow.player();
        check(p.package().name == "MU_OptionsHUD.fng" && text(p, "Title") == "Setup Player HUD", "package and title");
        check(values(s.flow) == "On,On,On,Race Leader,On", "first values: " + values(s.flow));
        for (const char* n : {"Title", "GaugesName_text", "ScoreData", "Highlight_01"})
            check(alpha(s.flow, n) > 60, std::string("can be seen: ") + n);
        check(alpha(s.flow, "Highlight_02") == 0, "one bar only");

        press(s.flow, MenuKey::Left);  // Gauges
        press(s.flow, MenuKey::Down);
        check(alpha(s.flow, "Highlight_01") == 0 && alpha(s.flow, "Highlight_02") > 60, "the bar moves");
        press(s.flow, MenuKey::Right);  // Position
        press(s.flow, MenuKey::Down, 2);
        press(s.flow, MenuKey::Left);
        check(values(s.flow) == "Off,Off,On,Lap Record,On", "Left goes forward (0x4d6af0): " + values(s.flow));
        press(s.flow, MenuKey::Right, 2);
        press(s.flow, MenuKey::Down);
        press(s.flow, MenuKey::Accept);
        check(values(s.flow) == "Off,Off,On,Off,On",
              "Right goes back and wraps, Enter does nothing: " + values(s.flow));
        press(s.flow, MenuKey::Right);  // Score
        press(s.flow, MenuKey::Down);
        check(focused(s.flow.player()) == "GaugesName", "from the last row to the first");
        press(s.flow, MenuKey::Back);
        check(s.flow.screen() == Screen::OptionsList && focused(s.flow.player()) == "OptionName_3", "back in DISPLAY");
        check(s.flow.take_option_changes().save && s.profiles.save_options(s.settings.options), "saved");
    }
    Start again(game_dir, dir);
    check(again.profiles.current() == "Max", "restart with the profile");
    open_setup(again.flow);
    check(values(again.flow) == "Off,Off,On,Off,Off", "restart: " + values(again.flow));
}

NFSU_TEST_DATA(hud_setup_in_the_race) {
    const std::vector<FengPackage> packages = hud::load_ingame_packages(game_dir);
    hud::HudState state;
    state.racers = 4;
    state.position = 2;
    state.style = true;
    state.checkpoint = 1;  // just passed, half a second behind the leader
    state.has_reference = true;
    state.reference_gap_ticks = hud::kTicksPerSecond / 2;
    // The layout as a profile file brings it.
    GameOptions o;
    for (const char* key : {"hud_gauges", "hud_lap_info", "hud_score", "hud_split_time"}) set_option(o, key, "off");
    hud::HudSettings changed;
    hud::apply_hud_options(o, changed);
    hud::HudModel plain(hud::single_race_package(packages)), chosen(hud::single_race_package(packages), changed);
    plain.update(state, 0.1f);
    chosen.update(state, 0.1f);
    for (const char* n : {"3rdPersonNeedle", "LapNumber", "SP_DATA", "SplitTimeText"}) {
        const int object = plain.screen().find(n);
        check(plain.screen().visible(object) && !chosen.screen().visible(object), std::string("switched off: ") + n);
    }
    check(chosen.screen().visible(chosen.screen().find("RacePositionNumber")), "the position stays");
}

NFSU_TEST_DATA(hud_setup_mouse) {
    const TempFolder dir("nfsu_test_hud_mouse");
    Start s(game_dir, dir);
    for (const char c : std::string("Max\r")) s.flow.type_char(c);
    open_setup(s.flow);
    const auto pointer_on = [&](const char* object) {
        const WorldTransform at = s.flow.player().world(find_named(s.flow.player(), object));
        MenuPointer p;
        p.x = at.origin_x;
        p.y = at.origin_y;
        p.inside = p.moved = true;
        return p;
    };
    const auto hover = [&](const char* object) {
        s.flow.point(pointer_on(object), nullptr);
        s.flow.update(150);
    };
    const auto click = [&](const char* object) {
        MenuPointer p = pointer_on(object);
        p.clicked = true;
        s.flow.point(p, nullptr);
        s.flow.update(150);
    };
    hover("LapInfoName");
    check(focused(s.flow.player()) == "LapInfoName" && values(s.flow) == "On,On,On,Race Leader,On", "pointing selects");
    click("LapInfoName");
    check(values(s.flow) == "On,On,On,Race Leader,On", "a click beside the arrows changes nothing");
    click("arrow_R_button_option2");
    click("arrow_L_button_option4");
    click("arrow_L_button_option5");
    check(values(s.flow) == "On,Off,On,Lap Record,Off" && focused(s.flow.player()) == "ScoreName",
          "arrows of any row: " + values(s.flow));
}
