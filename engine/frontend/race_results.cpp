#include "frontend/race_results.h"

#include <algorithm>
#include <cstdio>
#include <numeric>
#include <utility>

#include "core/log.h"
#include "frontend/feng_text.h"
#include "game/career_race.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kDisconnectedLabel = 0xa7db717f;  // "Disconnected", 0x49d5b0
constexpr uint32_t kNoTimeLabel = 0x61c9b7a2;        // "--:--.--", 0x49a347 and 0x49d714

uint32_t retired_label(int reason) {
    if (reason == kDisconnected) return kDisconnectedLabel;
    return reason == kDragBlownEngine ? kBlownEngineLabel : kTotaledLabel;
}

std::string no_time_text(const LanguageTable& language) {
    const std::u16string* text = language.find(kNoTimeLabel);
    return text ? to_utf8(*text) : "--:--.--";
}

// Time behind the winner. The original subtracts whole ticks (0x49a2fa, 0x49d6c9).
std::string gap_text(double time, double winner, TimeStyle style) {
    return format_race_time(race_ticks(time) - race_ticks(winner), kTimePlus, style);
}

std::string retired_text(int reason, const LanguageTable& language) {
    if (const std::u16string* text = language.find(retired_label(reason))) return to_utf8(*text);
    if (reason == kDisconnected) return "Disconnected";
    return reason == kDragBlownEngine ? "Blown Engine" : "Totaled!";
}

// Race between games: every player with his points, in the order of the host, which also holds for equal points.
std::vector<ResultRow> remote_drift_rows(const RaceSimulation& sim, const LanguageTable& language,
                                         const std::string& player) {
    std::vector<DriftScore> scores = sim.drift()->leaderboard();
    const auto racer = [&sim](const DriftScore& s) {
        return sim.race().racer(s.human ? 0 : static_cast<size_t>(s.id));
    };
    std::stable_sort(scores.begin(), scores.end(),
                     [&](const DriftScore& a, const DriftScore& b) { return racer(a).position < racer(b).position; });
    std::vector<ResultRow> rows;
    for (const DriftScore& s : scores) {
        const RacerStatus status = racer(s);
        ResultRow r;
        r.name = s.human ? player : s.name;
        r.car = sim.racer(s.human ? 0 : static_cast<size_t>(s.id)).car;
        r.time = status.retired ? retired_text(status.retired, language) : std::to_string(static_cast<int>(s.points));
        rows.push_back(std::move(r));
    }
    return rows;
}

std::string racer_name(const SimRacer& racer) {
    return racer.name.empty() ? racer.car : racer.name;
}

}  // namespace

std::string split_player_name(const LanguageTable& language, size_t player) {
    const std::u16string* text = language.find(player == 0 ? 0xd87133bc : 0xd87133bd);
    return text ? to_utf8(*text) : player == 0 ? "Player 1" : "Player 2";
}

std::string format_result_time(double s) {
    char buf[32];
    const int m = int(s / 60);
    std::snprintf(buf, sizeof(buf), "%d:%05.2f", m, s - m * 60);
    return buf;
}

namespace {

// Split screen drift: the two players, the higher score first.
std::vector<ResultRow> split_drift_rows(const RaceSimulation& sim, const LanguageTable& language) {
    std::vector<ResultRow> rows;
    for (size_t k = 0; k < sim.humans(); ++k) {
        ResultRow r;
        r.name = split_player_name(language, k);
        r.car = sim.racer(k).car;
        r.time = std::to_string(int(sim.drift(k)->total()));
        rows.push_back(std::move(r));
    }
    if (sim.drift(1)->total() > sim.drift(0)->total()) std::swap(rows[0], rows[1]);
    return rows;
}

std::string entrant_name(const CareerRun* run, int id, const std::string& fallback) {
    const CareerEntrant* e = run ? run->entrant(id) : nullptr;
    return e ? e->name : fallback;
}

std::string entrant_car(const CareerRun* run, int id, const std::string& fallback) {
    const CareerEntrant* e = run ? run->entrant(id) : nullptr;
    return e ? e->car : fallback;
}

// Drift: the leaderboard of the scoring.
std::vector<ResultRow> drift_rows(const RaceSimulation& sim, const DriftScoring& d, const CareerRun* run,
                                  const std::string& player) {
    std::vector<ResultRow> rows;
    for (const DriftScore& s : d.leaderboard()) {
        ResultRow r;
        r.name = s.human ? player : entrant_name(run, s.id, s.name);
        r.car = s.human ? sim.racer(0).car : entrant_car(run, s.id, s.name);
        r.time = std::to_string(int(s.points));
        if (s.human && d.best() > 0) r.best = "Best " + std::to_string(int(d.best()));
        rows.push_back(std::move(r));
    }
    return rows;
}

// The time of a racer, or why there is none.
std::string result_time(const RacerStatus& s, const LanguageTable& language, TimeStyle style) {
    std::string time = s.finished ? format_race_time(race_ticks(s.finish_time), 0, style)  // 0x49a2d3
                                  : no_time_text(language);
    if (s.knocked_out) {  // 0x49d5b0, state 3: "Knocked Out" instead of the time
        const std::u16string* text = language.find(0x5d82dba2);
        time = text ? to_utf8(*text) : "Knocked Out";
    }
    if (s.retired) time = retired_text(s.retired, language);  // the reason instead of the time
    return time;
}

// Every other race: the racers by place.
std::vector<ResultRow> placed_rows(const RaceSimulation& sim, const CareerRun* run, const ResultTexts& texts) {
    const bool split = sim.humans() > 1;
    const Race& race = sim.race();
    std::vector<size_t> order(sim.racer_count());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(),
                     [&](size_t a, size_t b) { return race.racer(a).position < race.racer(b).position; });
    const double winner = !order.empty() && race.racer(order[0]).finished ? race.racer(order[0]).finish_time : 0;
    std::vector<ResultRow> rows;
    for (size_t place = 0; place < order.size(); ++place) {
        const size_t k = order[place];
        const RacerStatus& s = race.racer(k);
        const int id = k == 0 ? 0 : 100 + int(k) - 1;
        ResultRow r;
        r.name = split    ? split_player_name(texts.language, k)
                 : k == 0 ? texts.player
                          : entrant_name(run, id, racer_name(sim.racer(k)));
        r.car = sim.racer(k).car;
        r.time = result_time(s, texts.language, texts.time_style);
        if (s.finished && !s.knocked_out && !s.retired && place > 0 && winner > 0)
            r.lead = gap_text(s.finish_time, winner, texts.time_style);                              // 0x49a327
        if (s.best_lap > 0) r.best = format_race_time(race_ticks(s.best_lap), 0, texts.time_style);  // 0x49a174
        rows.push_back(std::move(r));
    }
    return rows;
}

}  // namespace

std::vector<ResultRow> race_result_rows(const RaceSimulation& sim, const CareerRun* run, const ResultTexts& texts) {
    if (sim.drift() && sim.between_games()) return remote_drift_rows(sim, texts.language, texts.player);
    if (sim.drift() && sim.humans() > 1) return split_drift_rows(sim, texts.language);
    if (const DriftScoring* d = sim.drift()) return drift_rows(sim, *d, run, texts.player);
    return placed_rows(sim, run, texts);
}

DragStats race_drag_stats(const RaceSimulation& sim, const CareerRun* run, size_t racer, const ResultTexts& texts) {
    const Race& race = sim.race();
    const RacerStatus& r = race.racer(racer);
    const DragCar& c = sim.drag()->car(racer);
    const CareerEntrant* entrant = run && racer > 0 ? run->entrant(100 + int(racer) - 1) : nullptr;
    double winner = 0;
    for (size_t k = 0; k < sim.racer_count(); ++k)
        if (race.racer(k).finish_place == 1 && !race.racer(k).retired) winner = race.racer(k).finish_time;

    DragStats s;
    s.name = racer == 0 ? texts.player : entrant ? entrant->name : racer_name(sim.racer(racer));
    const bool home = r.finished && !r.retired;
    s.place = r.finished ? r.finish_place : 0;
    if (r.retired) s.retired_label = retired_label(r.retired);
    const std::string no_time = no_time_text(texts.language);
    s.time = home ? format_race_time(race_ticks(r.finish_time), kTimeZeros, texts.time_style) : no_time;     // 0x49d544
    s.behind = home && winner > 0 && r.finish_place > 1 ? gap_text(r.finish_time, winner, texts.time_style)  // 0x49d6d9
                                                        : no_time;
    s.top_speed_kmh = int(c.top_speed * 3.6f);
    s.perfect = c.perfect;
    s.shifts = c.shifts;
    return s;
}

StyleResult style_result(const StylePoints& style, int before, const std::vector<StyleReward>& rewards,
                         float reputation) {
    StyleResult out;
    for (const StyleLine& l : style.lines()) out.rows.push_back({l.name, l.points});
    out.multiplier = int((std::max)(reputation, 1.0f));
    out.before = before;
    const int after = before + style_award(style.total(), reputation);
    for (const StyleReward& r : rewards) {
        out.thresholds.push_back(r.threshold);
        if (r.threshold > before && r.threshold <= after) out.unlocked.push_back(r.name);
    }
    return out;
}

ResultsFlow::ResultsFlow(ShowScreen show, const RaceSimulation& sim, CareerRun* run, ResultTexts texts)
    : show_(std::move(show)), sim_(sim), run_(run), texts_(std::move(texts)) {
    show_results();
}

void ResultsFlow::show_results() {
    page_ = Page::Results;
    shown_for_ = 0;
    open_screen("PostRaceResults.fng");
    fill_results();
    log_line("Rennen: Ergebnis");
}

void ResultsFlow::refresh() {
    if (page_ == Page::Results) fill_results();
    if (page_ == Page::DragStats) fill_drag_stats(*screen_, race_drag_stats(sim_, run_, stats_racer_, texts_));
    if (reputation_ && (page_ == Page::Reputation || (page_ == Page::DragStats && stats_racer_ == 0)))
        fill_reputation(*screen_, *reputation_);
}

void ResultsFlow::fill_results() {
    const bool tournament = run_ && run_->is_tournament();
    fill_post_race_results(*screen_, tournament ? tournament_rows(*run_, false) : race_result_rows(sim_, run_, texts_),
                           texts_.language);
}

void ResultsFlow::show_drag_stats(size_t racer) {
    page_ = Page::DragStats;
    shown_for_ = 0;
    stats_racer_ = racer;
    DragStats s = race_drag_stats(sim_, run_, racer, texts_);
    if (sim_.humans() > 1) s.name = split_player_name(texts_.language, racer);
    open_screen("PostRaceStats.fng");
    fill_drag_stats(*screen_, s);
    if (reputation_ && racer == 0) fill_reputation(*screen_, *reputation_);
    log_line("Rennen: Statistik %s %s, Höchsttempo %d km/h, %d von %d Schaltungen perfekt",
             sim_.racer(racer).car.c_str(), s.time.c_str(), s.top_speed_kmh, s.perfect, s.shifts);
}

// The page of the drag statistics with only the name, the place and the points: the rest needs a drag race.
void ResultsFlow::show_reputation() {
    if (!reputation_) return;
    page_ = Page::Reputation;
    shown_for_ = 0;
    open_screen("PostRaceStats.fng");
    DragStats own;
    own.name = texts_.player;
    own.place = sim_.race().racer(0).position;
    fill_drag_stats(*screen_, own);
    for (int row = 1; row <= 5; ++row)
        for (const char* part : {"DataName_", "Data_"}) hide_named(*screen_, part + std::to_string(row));
    for (const char* arrow : {"mouse_over_L", "mouse_over_R"}) hide_named(*screen_, arrow);
    fill_reputation(*screen_, *reputation_);
    log_line("Race: online reputation %+d", *reputation_);
}

void ResultsFlow::show_standings() {
    page_ = Page::Standings;
    shown_for_ = 0;
    open_screen("PostRaceResults.fng");
    fill_post_race_results(*screen_, tournament_rows(*run_, true), texts_.language);
    log_line("Karriere: Gesamtwertung nach Etappe %d von %d", run_->stage_index() + 1, run_->stage_count());
}

void ResultsFlow::show_menu() {
    page_ = Page::Menu;
    shown_for_ = 0;
    buttons_ = post_race_buttons(*run_);
    open_screen("PostRaceMenu.fng");
    fill_post_race_menu(*screen_, buttons_);
    log_line("Karriere: Menü nach dem Rennen (%u Knöpfe)", unsigned(buttons_.size()));
}

int ResultsFlow::focused() const {
    return page_ == Page::Menu && screen_ ? post_race_focused(*screen_) : -1;
}

void ResultsFlow::show_style() {
    page_ = Page::Style;
    shown_for_ = 0;
    style_shown_ = 0;
    style_clock_ = 0;
    open_screen("StyleAnimator.fng");
    fill_style_animator(*screen_, style_, style_shown_, texts_.player);
    log_line("Rennen: Style-Punkte %d x %d, %u Posten", style_.sum(), style_.multiplier, unsigned(style_.rows.size()));
}

void ResultsFlow::show_reward(size_t index) {
    page_ = Page::Reward;
    shown_for_ = 0;
    reward_ = index;
    open_screen("RewardPopup.fng");
    fill_reward_popup(*screen_, style_.unlocked[index], texts_.language);
    log_line("Rennen: Style-Belohnung %u von %u", unsigned(index + 1), unsigned(style_.unlocked.size()));
}

std::optional<ResultsExit> ResultsFlow::leave() {
    if (!run_) return ResultsExit::Menu;
    show_menu();
    return std::nullopt;
}

std::optional<ResultsExit> ResultsFlow::choose(PostRaceAction action) {
    restarted_ = action == PostRaceAction::Restart || action == PostRaceAction::RestartRace ||
                 action == PostRaceAction::RestartEvent;
    switch (action) {
        case PostRaceAction::Continue:
        case PostRaceAction::QuitTournament:
            return ResultsExit::LeaveEvent;
        case PostRaceAction::NextRace:
            if (!run_->advance()) return std::nullopt;
            return ResultsExit::RunStage;
        case PostRaceAction::Restart:
        case PostRaceAction::RestartRace:
            run_->restart_stage();
            return ResultsExit::RunStage;
        case PostRaceAction::RestartEvent:
            run_->restart_event();
            return ResultsExit::RunStage;
        case PostRaceAction::Statistics:
            break;
    }
    return std::nullopt;
}

void ResultsFlow::open_screen(const std::string& package) {
    screen_ = show_(package);
    make_bar();
}

void ResultsFlow::make_bar() {
    bar_ = screen_ ? MenuBar::for_screen(bar_package_, *screen_) : nullptr;
}

bool ResultsFlow::request_quit() {
    if (!question_package_ || question_) return false;
    question_ = quit_question(*question_package_);
    return true;
}

std::optional<ResultsExit> ResultsFlow::answer(const ResultsKeys& keys) {
    if (keys.left) choose_answer(*question_, MenuKey::Left);
    if (keys.right) choose_answer(*question_, MenuKey::Right);
    if (!keys.accept && !keys.back) return std::nullopt;
    const bool quit = keys.accept && answer_is_ok(*question_);
    question_.reset();
    return quit ? std::optional(ResultsExit::Quit) : std::nullopt;
}

ResultsKeys ResultsFlow::point(const MenuPointer& pointer, const std::vector<Font>* fonts) {
    ResultsKeys keys;
    if (!screen_ || (!pointer.moved && !pointer.clicked)) return keys;
    const MenuMouse mouse(pointer, fonts, &texts_.language);
    if (bar_ && !question_) {
        if (const std::optional<BarAction> action = bar_->point(mouse)) {
            if (!pointer.clicked) return keys;
            keys.back = action == BarAction::Back;
            keys.accept = action == BarAction::Next;
            if (action == BarAction::Quit && question_package_) question_ = quit_question(*question_package_);
            return keys;
        }
    }
    PackagePlayer& front = question_ ? *question_ : *screen_;
    if (question_ || page_ == Page::Menu) {
        const int button = mouse.button(front);
        if (button >= 0) front.set_focus(button);
        keys.accept = pointer.clicked && button >= 0;
        return keys;
    }
    if (!pointer.clicked) return keys;
    const std::optional<MenuKey> arrow = mouse.arrow(front);
    keys.left = arrow == MenuKey::Left;
    keys.right = arrow == MenuKey::Right;
    // Pages without NEXT in the bar (statistics, reward) go on with a click anywhere else.
    keys.accept = !arrow && !(bar_ && bar_->has(BarAction::Next));
    return keys;
}

std::optional<ResultsExit> ResultsFlow::update(const ResultsKeys& keys, float dt) {
    if (question_) return answer(keys);
    shown_for_ += dt;
    const bool pilot = auto_advance_ > 0 && shown_for_ > auto_advance_;
    if (page_ == Page::Style) return update_style_page(keys, dt, pilot);
    if (page_ == Page::Reward) {
        if (!keys.accept && !keys.back && !pilot) return std::nullopt;
        if (reward_ + 1 >= style_.unlocked.size()) return leave();
        show_reward(reward_ + 1);
        return std::nullopt;
    }
    if (page_ != Page::Menu) return update_result_page(keys, pilot);
    if (keys.up) screen_->move_focus(0, -1);
    if (keys.down) screen_->move_focus(0, 1);
    if (!keys.accept && !pilot) return std::nullopt;
    const int i = post_race_focused(*screen_);
    if (i < 0 || size_t(i) >= buttons_.size()) return std::nullopt;
    shown_for_ = 0;
    return choose(buttons_[size_t(i)].action);
}

// The rows come in one after the other, each as long as its flashing (script "Flashy", 0.6 s is a guess); a key jumps
// to the end (0x49f7a0), the next one turns the page.
std::optional<ResultsExit> ResultsFlow::update_style_page(const ResultsKeys& keys, float dt, bool pilot) {
    const size_t n = style_.rows.size();
    const bool key = keys.accept || keys.back;
    if (style_shown_ < n) {
        style_clock_ += dt;
        const size_t next = key ? n : (std::min)(n, size_t(style_clock_ / 0.6f));
        if (next != style_shown_) {
            style_shown_ = next;
            shown_for_ = 0;
            fill_style_animator(*screen_, style_, style_shown_, texts_.player);
        }
        return std::nullopt;
    }
    if (!key && !pilot) return std::nullopt;
    if (style_.unlocked.empty()) return leave();
    show_reward(0);
    return std::nullopt;
}

// Results, the statistics of a drag race, reputation and standings: on to the next page or to the menu.
std::optional<ResultsExit> ResultsFlow::update_result_page(const ResultsKeys& keys, bool pilot) {
    if (page_ == Page::DragStats) {
        const size_t n = sim_.racer_count();
        if (keys.left) show_drag_stats((stats_racer_ + n - 1) % n);
        if (keys.right) show_drag_stats((stats_racer_ + 1) % n);
    }
    if (!keys.accept && !keys.back && !pilot) return std::nullopt;
    if (page_ == Page::Results && sim_.drag()) {
        show_drag_stats(0);
        return std::nullopt;
    }
    if (page_ == Page::Results && reputation_) {
        show_reputation();
        return std::nullopt;
    }
    if (run_ && page_ != Page::Standings && run_->is_tournament())
        show_standings();
    else if (style_.sum() != 0)
        show_style();
    else
        return leave();
    return std::nullopt;
}

}  // namespace nfsu::frontend
