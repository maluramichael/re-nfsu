// The parts of the race display that compare the racers: split time, leaderboard with its three views, milestones of
// the drift. Rules and addresses (Speed.exe 1.4): docs/module-hud.md.
#include <algorithm>
#include <string>

#include "hud/hud_formulas.h"
#include "hud/hud_model.h"

namespace nfsu::hud {
namespace {

constexpr int32_t kSplitShown = 3 * kTicksPerSecond;      // 0x6cc7ac
constexpr int32_t kBoardMain = 10 * kTicksPerSecond;      // 0x6cca94
constexpr int32_t kBoardOther = 2 * kTicksPerSecond;      // 0x6ccc00, names and cars
constexpr int32_t kMilestoneShown = 2 * kTicksPerSecond;  // 0x6ccc00
constexpr float kLostDriftShown = 1.0f;                   // s, 0x6b6b78
constexpr uint32_t kRunningDrift = 0xffffff00;            // 0x4a7727
constexpr uint32_t kBonusDrift = 0xffff8020;              // 0x4a7715
constexpr uint32_t kLostDrift = 0xff800000;               // 0x4a88ab

// Value of the split time, 0 = nothing to show.
int32_t split_value(const HudState& s, SplitTimeMode mode, bool lap_done) {
    switch (mode) {
        case SplitTimeMode::RaceLeader:  // 0x4a1d00
            return s.has_reference ? s.reference_gap_ticks : 0;
        case SplitTimeMode::LapRecord:  // 0x4a1e20
            return lap_done ? s.last_lap_ticks : 0;
        case SplitTimeMode::BestLap: {  // 0x4a1d90
            if (!lap_done) return 0;
            // The best lap already includes this one: a new best lap is measured with the lap before it.
            const int32_t d = s.last_lap_ticks - s.best_lap_ticks;
            return d != 0 ? d : s.previous_lap_ticks - s.best_lap_ticks;
        }
        case SplitTimeMode::LastLap:  // 0x4a1e80
            return lap_done && s.laps_timed >= 2 ? s.last_lap_ticks - s.previous_lap_ticks : 0;
        case SplitTimeMode::Off:
            break;
    }
    return 0;
}

}  // namespace

void HudModel::update_split(const HudState& s) {
    // Counted while the display is off too, so that switching it on does not show an old time.
    const bool lap_done = s.laps_timed > split_laps_;
    const bool passed = lap_done || s.checkpoint > split_checkpoint_;
    split_laps_ = s.laps_timed;
    split_checkpoint_ = s.checkpoint;
    if (!split_.active(mask_)) {
        split_shown_ = false;
        return;
    }
    const int32_t value = passed ? split_value(s, settings_.split_time, lap_done) : 0;
    if (value != 0) {
        screen_.set_text(split_text_, format_race_time(value, kTimePlus, settings_.time_style));
        if (!split_shown_) {  // 0x4a1ee0: a time still on the screen only changes its text
            split_since_ = s.clock_ticks;
            screen_.run_script(split_text_, value > 0 ? "ZoominRed" : "ZoominGreen");
        }
        split_shown_ = true;
    } else if (!passed && s.clock_ticks - split_since_ > kSplitShown) {
        split_shown_ = false;
    }
    screen_.set_visible(split_text_, split_shown_);
}

// 10 s gaps or points, 2 s names, 10 s gaps or points, 2 s cars.
void HudModel::advance_board_view(int32_t now) {
    if (!board_clock_set_) {
        board_clock_set_ = true;
        board_since_ = now;
    }
    if (now - board_since_ <= (board_view_ == BoardView::Main ? kBoardMain : kBoardOther)) return;
    board_since_ = now;
    if (board_view_ == BoardView::Main) {
        board_view_ = board_cars_next_ ? BoardView::Cars : BoardView::Names;
        return;
    }
    board_cars_next_ = board_view_ == BoardView::Names;
    board_view_ = BoardView::Main;
}

void HudModel::show_board_value(int object, const HudState::BoardRow& r, const HudState& s) {
    const bool own_name = r.human && !s.drift;  // outside drift the player's row keeps the name
    if (board_view_ == BoardView::Cars && r.car_label != 0 && !own_name)
        screen_.set_label(object, r.car_label);  // 0x4a37d0, 0x4a3020
    else if (board_view_ != BoardView::Main || own_name)
        screen_.set_text(object, r.name);  // 0x4a3690, 0x4a2ef0
    else if (s.drift)
        screen_.set_text(object, std::to_string(r.points));  // 0x4a34c0
    else if (r.status != 0)
        screen_.set_label(object, r.status);  // 0x4a31e0
    else
        screen_.set_text(object, format_race_time(r.gap_ticks, kTimePlus, settings_.time_style));
}

void HudModel::update_leaderboard(const HudState& s) {
    advance_board_view(s.clock_ticks);
    const auto player = std::find_if(s.board.begin(), s.board.end(), [](const auto& r) { return r.human; });
    const int place = player == s.board.end() ? 0 : int(player - s.board.begin());
    const std::vector<int> order = leaderboard_order(place, int(s.board.size()), int(board_lines_.size()));
    for (size_t i = 0; i < board_lines_.size(); ++i) {
        BoardLine& line = board_lines_[i];
        const bool on = i < order.size();
        for (const int o : {line.data, line.place, line.backing, line.text_backing}) screen_.set_visible(o, on);
        if (!on) continue;
        const HudState::BoardRow& r = s.board[size_t(order[i])];
        if (line.colored != int(r.human)) {
            screen_.run_script(line.backing, r.human ? "SetPlayerColor" : "Init");
            line.colored = int(r.human);
        }
        screen_.set_text(line.place, std::to_string(order[i] + 1) + ":");
        show_board_value(line.data, r, s);
    }
}

void HudModel::update_milestone(const HudState& s) {
    if (s.drift_milestone != 0) {
        milestone_shown_ = true;
        milestone_since_ = s.clock_ticks;
        screen_.set_label(drift_comment_, s.drift_milestone);
    } else if (s.clock_ticks - milestone_since_ > kMilestoneShown) {
        milestone_shown_ = false;
    }
    screen_.set_visible(drift_comment_, milestone_shown_);
}

// "Total" (end of 0x4a7660) and the running drift (0x4a83c0, 0x4a85e0, 0x4a87b0). A drift shows once it counts, yellow
// or orange on the bonus surface (0x4a7703). A lost one keeps its last number in red for 1 s (0x6b6b78).
void HudModel::update_drift_points(const HudState& s, float dt) {
    if (s.drift_total != drift_total_shown_) {
        drift_total_shown_ = s.drift_total;
        screen_.set_text(drift_total_, std::to_string(s.drift_total));
        screen_.run_script(drift_total_, "Highlight");
        screen_.run_script(drift_total_title_, "Highlight");
    }
    drift_red_for_ -= dt;
    if (s.drift_broken > drift_broken_shown_) {
        drift_red_for_ = kLostDriftShown;
        milestone_shown_ = false;  // 0x4a86a1
        screen_.set_visible(drift_comment_, milestone_shown_);
    }
    drift_broken_shown_ = s.drift_broken;
    if (s.drift_valid) {
        drift_red_for_ = 0;
        screen_.set_text(drift_points_, std::to_string(s.drift_current));
    }
    const uint32_t color = drift_red_for_ > 0 ? kLostDrift : s.drift_bonus ? kBonusDrift : kRunningDrift;
    for (const int o : {drift_points_, drift_title_}) {
        screen_.set_color(o, color);
        screen_.set_visible(o, s.drift_valid || drift_red_for_ > 0);
    }
}

}  // namespace nfsu::hud
