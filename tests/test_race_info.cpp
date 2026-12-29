// Race display: split time, leaderboard views, colours of the nitrous bars, milestones of the drift, and the time table
// behind the gaps. Rules with addresses: docs/module-hud.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/road_network.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "game/drift_scoring.h"
#include "game/lap_time_table.h"
#include "game/race_simulation.h"
#include "game/rubber_band.h"
#include "hud/hud.h"
#include "hud/hud_formulas.h"
#include "hud/hud_model.h"

using namespace nfsu;
using namespace nfsu::hud;
using nfsu::test::check;

namespace {

constexpr int32_t kSecond = kTicksPerSecond;
// Two nodes of 1001 have a line 9 and 11 cm outside the edge in the game file itself.
constexpr float kEdgeTolerance = 0.12f;  // m

bool inside_road(const RoadNode& n, Vec3 p) {
    const Vec3 off = p - n.position;
    const float right = off.x * n.forward.y - off.y * n.forward.x;  // in node order, like the widths
    return right >= -n.width_left - kEdgeTolerance && right <= n.width_right + kEdgeTolerance;
}

struct Display {
    std::vector<frontend::FengPackage> packages;
    HudModel model;
    HudState state;

    explicit Display(const std::string& game_dir, HudSettings set = {})
        : packages(load_ingame_packages(game_dir)),
          model(set.drift ? *frontend::find_package(packages, "HUD_Drift.fng") : single_race_package(packages), set) {
        state.racers = 4;
        state.clock_ticks = 40 * kSecond;
        state.drift = set.drift;
    }
    void frame(double seconds = 1.0 / 60) {
        state.clock_ticks += int32_t(seconds * kSecond);
        model.update(state, float(seconds));
    }
    int find(const char* name) const { return model.screen().find(name); }
    bool visible(const char* name) const { return model.screen().visible(find(name)); }
    std::string text(const char* name) const {
        const std::u16string& t = model.screen().player().state(find(name)).text;
        std::string out;
        for (const char16_t c : t) {
            out += static_cast<char>(c);  // MSVC: C4244 when the iterators do it
        }
        return out;
    }
    uint32_t label(const char* name) const {
        const auto& o = model.screen().player().state(find(name));
        return o.has_text ? 0 : o.label_hash;
    }
    bool script(const char* name, const char* script_name) const {
        return model.screen().script_running(find(name), script_name);
    }
};

HudSettings split_mode(SplitTimeMode mode) {
    HudSettings s;
    s.split_time = mode;
    return s;
}

HudSettings drift_mode() {
    HudSettings s;
    s.drift = true;
    return s;
}

// A drift display fed by the real scoring, several simulation steps of 1/60 s per frame.
struct DriftRun {
    Display display;
    DriftScoring scoring;
    DriftFrame step;

    DriftRun(const std::string& game_dir, const ChunkFile& globalb)
        : display(game_dir, drift_mode()),
          scoring(load_style_item(globalb, 0), load_racer_ai_tuning(globalb), 0, 400, 1, {}, 0, {"A", "B", "C"}, 1) {
        step.dt = 1.0f / 60;
        step.now = 1;
        step.speed = step.forward_speed = 20;
        step.yaw_rate = 0.5f;
    }
    // slip in rad: 0.4 drifts, 0 ends the drift.
    void frame(int steps, float slip, float impact = 0) {
        for (int i = 0; i < steps; ++i) {
            step.now += 1.0 / 60;
            step.progress += 0.0005f;
            step.slip = slip;
            step.impact = i == 0 ? impact : 0;
            scoring.update(step);
        }
        HudState& s = display.state;
        s.drift_threshold = scoring.next_threshold();
        s.drift_current = int(scoring.current());
        s.drift_valid = scoring.valid();
        s.drift_bonus = scoring.bonus() != 1;
        s.drift_total = int(scoring.total());
        s.drift_broken = scoring.broken();
        display.frame(steps / 60.0);
    }
    uint32_t color(const char* name) const { return display.model.screen().color(display.find(name)); }
};

HudState::BoardRow row(const char* name, int32_t gap, uint32_t car) {
    HudState::BoardRow r;
    r.name = name;
    r.gap_ticks = gap;
    r.car_label = car;
    return r;
}

HudState::BoardRow player_row(uint32_t car) {
    HudState::BoardRow r = row("Me", 0, car);
    r.human = true;
    return r;
}

}  // namespace

NFSU_TEST_DATA(hud_split_time) {
    {
        Display d(game_dir, split_mode(SplitTimeMode::RaceLeader));
        d.state.has_reference = true;
        d.state.reference_gap_ticks = 2 * kSecond;
        d.frame();
        check(!d.visible("SplitTimeText"), "nothing before the first checkpoint");
        d.state.checkpoint = 1;
        d.frame();
        check(d.visible("SplitTimeText") &&
                  d.text("SplitTimeText") == format_race_time(2 * kSecond, kTimePlus, TimeStyle::Points),
              "checkpoint: behind the leader, " + d.text("SplitTimeText"));
        check(d.script("SplitTimeText", "ZoominRed"), "behind: red");
        d.frame(2.9);
        check(d.visible("SplitTimeText"), "still there after 2.9 s");
        d.frame(0.2);
        check(!d.visible("SplitTimeText"), "gone after more than 3 s");
        d.state.checkpoint = 2;
        d.state.reference_gap_ticks = -kSecond;
        d.frame();
        check(d.visible("SplitTimeText") && d.script("SplitTimeText", "ZoominGreen") &&
                  d.text("SplitTimeText") == format_race_time(-kSecond, kTimePlus, TimeStyle::Points),
              "in the lead: green and negative, " + d.text("SplitTimeText"));
    }
    HudSettings off = split_mode(SplitTimeMode::Off);
    off.features &= ~0x4u;
    Display d(game_dir, off);
    d.state.has_reference = true;
    d.state.reference_gap_ticks = kSecond;
    d.state.checkpoint = 1;
    d.frame();
    check((d.model.mask().lo & 0x80) == 0 && !d.visible("SplitTimeText"), "Off: not on the screen");
}

NFSU_TEST_DATA(hud_split_time_of_laps) {
    struct Lap {
        int32_t last, previous, best;
        int32_t shown;  // 0 = nothing
    };
    const int32_t t1 = 80 * kSecond, t2 = 78 * kSecond, t3 = 79 * kSecond;
    const auto drive = [&](SplitTimeMode mode, const std::vector<Lap>& laps, const char* what) {
        Display d(game_dir, split_mode(mode));
        d.state.has_reference = true;
        d.state.reference_gap_ticks = kSecond;
        d.frame();
        d.state.checkpoint = 1;
        d.frame();
        check(!d.visible("SplitTimeText"), std::string(what) + ": nothing at a checkpoint");
        for (const Lap& l : laps) {
            ++d.state.laps_timed;
            ++d.state.checkpoint;
            d.state.last_lap_ticks = l.last;
            d.state.previous_lap_ticks = l.previous;
            d.state.best_lap_ticks = l.best;
            d.frame();
            check(d.visible("SplitTimeText") == (l.shown != 0), std::string(what) + ": shown or not");
            if (l.shown != 0)
                check(d.text("SplitTimeText") == format_race_time(l.shown, kTimePlus, TimeStyle::Points) &&
                          d.script("SplitTimeText", l.shown > 0 ? "ZoominRed" : "ZoominGreen"),
                      std::string(what) + ": " + d.text("SplitTimeText"));
            d.frame(3.5);
        }
    };
    drive(SplitTimeMode::LapRecord, {{t1, 0, t1, t1}, {t2, t1, t2, t2}}, "Lap Record");
    drive(SplitTimeMode::BestLap, {{t1, 0, t1, -t1}, {t2, t1, t2, t1 - t2}, {t3, t2, t2, t3 - t2}}, "Best Lap");
    drive(SplitTimeMode::LastLap, {{t1, 0, t1, 0}, {t2, t1, t2, t2 - t1}, {t3, t2, t2, t3 - t2}}, "Last Lap");
}

NFSU_TEST(hud_leaderboard_order) {
    using V = std::vector<int>;
    check(leaderboard_order(0, 4, 4) == V({0, 1, 2, 3}) && leaderboard_order(3, 4, 4) == V({0, 1, 2, 3}) &&
              leaderboard_order(1, 4, 4) == V({0, 1, 2, 3}),
          "four racers: all by place");
    check(leaderboard_order(0, 1, 4) == V({0}) && leaderboard_order(1, 2, 4) == V({0, 1}), "one and two racers");
    check(leaderboard_order(3, 6, 4) == V({0, 2, 3, 4}), "six racers: the leader and those next to the player");
    check(leaderboard_order(5, 6, 4) == V({0, 3, 4, 5}), "six racers, last place");
}

NFSU_TEST_DATA(hud_leaderboard_views) {
    // std::string: hashed at run time, v141 reports the overflow in a constant expression (C4307)
    const uint32_t golf = string_hash(std::string("CAR_MODEL_NAME_GOLF"));
    const uint32_t civic = string_hash(std::string("CAR_MODEL_NAME_CIVIC"));
    Display d(game_dir);
    d.state.board = {row("Ann", -3 * kSecond, golf), player_row(civic), row("Ben", kSecond, civic)};
    d.state.board[2].status = 0xd4293449;
    d.frame();
    const auto main_view = [&](const std::string& what) {
        check(d.text("LBData_1") == format_race_time(-3 * kSecond, kTimePlus, TimeStyle::Points),
              what + ": gap " + d.text("LBData_1"));
        check(d.text("LBData_2") == "Me", what + ": the player's own row has the name");
        check(d.label("LBData_3") == 0xd4293449, what + ": a racer in the finish has a text");
    };
    main_view("first 10 s");
    check(d.visible("LBData_3") && !d.visible("LBData_4") && !d.visible("LeaderText_4") && !d.visible("LBBacking_4") &&
              !d.visible("LBTextBacking_4"),
          "three racers: no fourth row");
    check((d.model.screen().color(d.find("LBBacking_2")) & 0xffffff) !=
              (d.model.screen().color(d.find("LBBacking_1")) & 0xffffff),
          "the player's row has its own colour");
    d.frame(9.9);
    main_view("after 9.9 s");
    d.frame(0.2);
    check(d.text("LBData_1") == "Ann" && d.text("LBData_2") == "Me" && d.text("LBData_3") == "Ben", "then the names");
    d.frame(2.1);
    main_view("after the names");
    d.frame(10.1);
    check(d.label("LBData_1") == golf && d.text("LBData_2") == "Me" && d.label("LBData_3") == civic, "then the cars");
    d.frame(2.1);
    main_view("after the cars");
    d.frame(10.1);
    check(d.text("LBData_1") == "Ann", "and the names again");

    d.state.time_limit_ticks = 100 * kSecond;
    d.frame();
    check(!d.visible("LBData_1"), "no leaderboard in a time trial");

    HudSettings drift;
    drift.drift = true;
    Display p(game_dir, drift);
    p.state.board = {row("Ann", 0, golf), player_row(civic)};
    p.state.board[0].points = 1234;
    p.frame();
    check(p.text("LBData_1") == "1234" && p.text("LBData_2") == "0" && p.text("LeaderText_2") == "2:", "drift: points");
    p.frame(10.1);
    check(p.text("LBData_1") == "Ann" && p.text("LBData_2") == "Me", "drift: names");
    p.frame(2.1);
    p.frame(10.1);
    check(p.label("LBData_1") == golf && p.label("LBData_2") == civic, "drift: cars, the player's too");
}

NFSU_TEST_DATA(hud_nitrous_colors) {
    const uint32_t base = 0x9600ff00;
    using Bars = std::array<uint32_t, 6>;
    check(nitro_bar_colors(base, 6, 6) == Bars({base, base, base, base, base, base}), "full: all in full colour");
    check(nitro_bar_colors(base, 6, 0) == Bars({0xff00, 0xff00, 0xff00, 0xff00, 0xff00, 0xff00}), "empty: none");
    // 2.5 of 6 bars: the two lowest full, the one above at half of 192.
    check(nitro_bar_colors(base, 12, 5) == Bars({0xff00, 0xff00, 0xff00, 96u << 24 | 0xff00, base, base}),
          "2.5 bars left");
    Display d(game_dir);
    d.state.nitro_seconds = 6;
    d.state.nitro_left = 6;
    d.frame();
    const uint32_t full = d.model.screen().color(d.find("NOS_bar_6_1"));
    check(full >> 24 != 0 && d.visible("NOS_bar_6_1"), "full bar visible");
    d.state.nitro_left = 4.5f;
    d.frame();
    const auto color = [&](const char* n) { return d.model.screen().color(d.find(n)); };
    check(color("NOS_bar_6_1") >> 24 == 0 && color("NOS_bar_6_2") >> 24 == 96 && color("NOS_bar_6_3") == full &&
              color("NOS_bar_6_6") == full,
          "4.5 of 6 s: the first bar empty, the second fading");
    d.state.nitro_left = 6;
    d.frame();
    check(color("NOS_bar_6_1") == full, "filled up again");
}

NFSU_TEST_DATA(hud_drift_milestone) {
    HudSettings set;
    set.drift = true;
    Display d(game_dir, set);
    d.frame();
    check(d.find("Comment_DATA") >= 0 && !d.visible("Comment_DATA"), "no milestone yet");
    d.state.drift_milestone = 0x1d1073f0;
    d.frame();
    d.state.drift_milestone = 0;
    check(d.visible("Comment_DATA") && d.label("Comment_DATA") == 0x1d1073f0, "milestone: GOOD DRIFT");
    d.frame(1.9);
    check(d.visible("Comment_DATA"), "there for 2 s");
    d.frame(0.2);
    check(!d.visible("Comment_DATA"), "then gone");
}

// Credit and loss of a drift last one simulation step each: neither may get lost when a frame holds more of them.
NFSU_TEST_DATA(hud_drift_points) {
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    // The step of the credit falls on another place in the frame with every length of the drift.
    for (const int steps : {1, 2, 3}) {
        for (int length = 60; length < 60 + steps; ++length) {
            DriftRun d(game_dir, globalb);
            d.frame(length, 0.4f);
            for (int i = 0; i < 30; i += steps) d.frame(steps, 0);
            const std::string at = std::to_string(steps) + " steps per frame, drift of " + std::to_string(length);
            check(d.scoring.total() > 0 && d.display.text("SP_DRIFT_TOTAL") == std::to_string(int(d.scoring.total())),
                  at + ": Total " + d.display.text("SP_DRIFT_TOTAL"));
            check(!d.display.visible("SP_Drift_Point"), at + ": the running points are gone");

            d.frame(length, 0.4f);
            const std::string last = d.display.text("SP_Drift_Point");
            d.frame(steps, 0.4f, 10);
            check(d.display.visible("SP_Drift_Point") && d.color("SP_Drift_Point") == 0xff800000 &&
                      d.color("SP_Drift_Title") == 0xff800000 && d.display.text("SP_Drift_Point") == last,
                  at + ": lost in a contact, the last number in red");
        }
    }
}

NFSU_TEST_DATA(hud_drift_colours) {
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    DriftRun d(game_dir, globalb);
    d.frame(3, 0.4f);
    check(d.scoring.current() > 0 && !d.display.visible("SP_Drift_Point"), "too short to count yet: no points");
    d.frame(20, 0);
    check(d.scoring.broken() == 0 && !d.display.visible("SP_Drift_Point"), "ended too early: nothing in red");
    d.frame(60, 0.4f);
    check(d.display.visible("SP_Drift_Point") && d.color("SP_Drift_Point") == 0xffffff00 &&
              d.color("SP_Drift_Title") == 0xffffff00,
          "running: yellow (0x4a7727)");
    d.step.bonus_wheels = 2;
    d.frame(1, 0.4f);
    check(d.color("SP_Drift_Point") == 0xffff8020 && d.color("SP_Drift_Title") == 0xffff8020,
          "bonus surface: orange (0x4a7715)");
    d.step.bonus_wheels = 0;
    d.display.state.drift_milestone = 0x1d1073f0;
    d.frame(1, 0.4f);
    d.display.state.drift_milestone = 0;
    check(d.color("SP_Drift_Point") == 0xffffff00 && d.display.visible("Comment_DATA"), "back on the road: yellow");
    d.frame(1, 0.4f, 10);
    check(!d.display.visible("Comment_DATA"), "lost: the milestone goes too (0x4a86a1)");
    d.frame(57, 0);
    check(d.display.visible("SP_Drift_Point"), "red for 1 s");
    d.frame(6, 0);
    check(!d.display.visible("SP_Drift_Point"), "then gone");
}

// The offset of a racing line counts across the direction of travel, not across the node order.
NFSU_TEST_DATA(racing_line_inside_road) {
    const RoadNetwork roads = load_road_network(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    for (int slot = 0; slot < 2 * kRacingLines; ++slot) {
        const int side = slot / kRacingLines, line = slot % kRacingLines;
        int nodes = 0, inside = 0;
        for (const RoadSection& s : roads.sections) {
            if (!s.racing_line[size_t(slot)]) continue;
            nodes += int(s.nodes.size());
            inside += int(std::count_if(s.nodes.begin(), s.nodes.end(),
                                        [&](const RoadNode& n) { return inside_road(n, n.line_point(side, line)); }));
        }
        std::printf("     1001 %s, line %d: %d of %d nodes inside\n", side ? "reverse" : "forward", line, inside,
                    nodes);
        check(nodes > 0 && inside == nodes, "the racing line lies inside the road at every node");
    }
}

// The gap at the start of the lap, over the finish line and against the time the AI really needs.
NFSU_TEST_DATA(lap_time_table) {
    const LapTimeTable flat;
    check(std::fabs(flat.lap_seconds() - 180) < 1e-6 && std::fabs(flat.seconds(1.25f) - 225) < 1e-3,
          "without a racing line 180 s per lap");
    RacerStatus ahead, behind;
    ahead.progress = 1.0f;
    behind.progress = 0.9f;
    check(std::fabs(time_gap(flat, behind, ahead, 100) - 18) < 1e-3 &&
              std::fabs(time_gap(flat, ahead, behind, 100) + 18) < 1e-3,
          "behind is positive, ahead negative");
    ahead.finished = true;
    ahead.max_lap = 1;
    ahead.finish_time = 90;
    check(std::fabs(time_gap(flat, behind, ahead, 100) - 28) < 1e-3, "the other one is in the finish for 10 s");

    for (const bool reverse : {false, true}) {
        RaceSetup setup;
        setup.track_id = 1001;
        setup.reverse = reverse;
        setup.laps = 1;
        setup.autodrive = true;
        setup.opponent_cars = {"CIVIC"};
        RaceSimulation sim(game_dir, setup);
        const LapTimeTable& table = sim.lap_time_table();
        double last = -1;
        bool rising = true;
        for (int i = 0; i <= 1000; ++i) {
            const double t = table.seconds(float(i) / 500.0f);
            rising = rising && t > last;
            last = t;
        }
        check(rising, "the time only rises");
        check(std::fabs(table.seconds(2.0f) - 2 * table.lap_seconds()) < 0.01, "two laps are twice one");
        for (int i = 0; i < 60 * 300 && !sim.race().racer(0).finished; ++i) sim.update(1.0f / 60.0f);
        const double driven = sim.race().racer(0).finish_time;
        std::printf("     1001 %s: table %.1f s, driven %.1f s\n", reverse ? "reverse" : "forward", table.lap_seconds(),
                    driven);
        check(driven > table.lap_seconds() * 0.7 && driven < table.lap_seconds() * 1.8, "near the time the AI needs");
    }
}
