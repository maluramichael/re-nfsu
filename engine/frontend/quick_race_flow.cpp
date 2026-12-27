// Track selection and options screen of the quick race, part of FrontEndFlow. How the original does it, with the
// addresses: docs/frontend/quick-race.md.
#include <algorithm>
#include <cstdio>
#include <string>

#include "core/hash.h"
#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kBestTimeObject = 0x8b7e7e2b;  // text of the track selection (0x4bafc3), "LapTime"
constexpr uint32_t kBestTimeLabel = 0xf2fd350c;   // "Best Time:"
constexpr uint32_t kPointsLabel = 0xbd13dad3;     // "POINTS:"
constexpr uint32_t kLapLabel = 0x5f160315;        // "Lap"
constexpr uint32_t kLapsLabel = 0xbf9c;           // "Laps"
constexpr int kDefaultDriftLaps = 4;              // 0x4bad69

constexpr uint32_t kLengthLabel = 0x79e8a895;  // TRACK_LENGTH
constexpr uint32_t kKilometres = 0xbcea;
constexpr uint32_t kMiles = 0x3458a59;
constexpr float kMilesPerMetre = 0.000625f;  // the original counts 1600 m as a mile

constexpr uint32_t kSeriesQuestion = 0xc95eec85;  // CONFIRM_MULTI_TRACK_RACE
constexpr int kSeriesSlots = 8;                   // MultiTrack_1 .. MultiTrack_8

constexpr int kOptionSlots = 5;  // Option1Text .. Option5Text
constexpr uint32_t kOn = 0x63c, kOff = 0xccfa;
constexpr uint32_t kTrafficLabels[] = {0x896bcb4d, 0xb6bd9c95, 0x907c555e, 0xb672f15a};  // TRAFFIC_NONE .. HEAVY
constexpr uint32_t kSkillLabels[] = {0xdbbb4e8f, 0xcab262de, 0xdbbcf37c};                // SKILL_EASY .. HARD

uint32_t row_label(QuickRaceRow row) {
    switch (row) {
        case QuickRaceRow::Laps:
            return 0x7675125b;  // NUMBER_LAPS_TEXT
        case QuickRaceRow::Races:
            return 0x379d6c40;  // NUM_RACES_TEXT
        case QuickRaceRow::CatchUp:
            return 0xf002b50b;  // CATCHUP_TEXT
        case QuickRaceRow::Traffic:
            return 0x896eec62;  // TRAFFIC_TEXT
        case QuickRaceRow::Skill:
            return 0x86fbaacc;  // AISKILL_TEXT
    }
    return 0;
}

constexpr uint32_t kLeft = 0x9120409e, kRight = 0xb5971bf1;
constexpr uint32_t kForward = 1;  // kind of an answer: hand a message on to another object

// The rows of the package pass their messages on: button, label, value and marking bar, or the arrow of the side.
// PackagePlayer::send only runs the scripts of the object itself.
void send_along(PackagePlayer& player, int object, uint32_t message, int depth = 0) {
    if (object < 0 || depth > 3) return;
    player.send(object, message);
    for (const MessageHandler& h : player.package().objects[size_t(object)].handlers) {
        if (h.message != message) continue;
        for (const Response& r : h.responses)
            if (r.kind == kForward) send_along(player, player.package().find_guid(r.target), r.param, depth + 1);
    }
}

std::string option_name(int n, const char* part) {
    return "Option" + std::to_string(n) + part;
}

}  // namespace

QuickRaceSettings& FrontEndFlow::quick_race() {
    Career* c = career_.career();
    return c ? c->quick_race() : own_quick_race_;
}

const QuickRaceSettings& FrontEndFlow::quick_race() const {
    const Career* c = career_.career();
    return c ? c->quick_race() : own_quick_race_;
}

const TrackInfo* FrontEndFlow::track_info() const {
    const auto t = std::find_if(tracks_.begin(), tracks_.end(), [&](const TrackInfo& i) { return i.id == track_id(); });
    return t == tracks_.end() ? nullptr : &*t;
}

bool FrontEndFlow::track_locked() const {
    const Career* c = career_.career();
    return c && (c->active() || profiles_.has_profile()) && !track_entries_.empty() &&
           !c->track_unlocked(track_id(), reverse() ? 1 : 0);
}

// Several tracks need the number of races and laps before the first track is chosen, so the options come first there.
Screen FrontEndFlow::after_car() const {
    return mode_ == RaceMode::SeveralTracks ? Screen::RaceOptions : Screen::TrackSelect;
}

void FrontEndFlow::setup_track_select() {
    // Parts the game shows only when needed: controller hint, lock, heading for two players, difficulty.
    for (const char* name : {"ControllerMessage", "LockedIcon", "SplitScreen", "Difficulty", "Level"})
        hide_prefixed(*player_, name);
    if (mode_ != RaceMode::SeveralTracks) hide_prefixed(*player_, "MultiTrackSelect_Group");
    track_entries_.clear();
    for (const TrackEntry& t : quick_race_tracks(tracks_, mode_))
        if (language_.find(string_hash(track_name_label(t.id)))) track_entries_.push_back(t);
    // The track of the profile, else the first open one, else the first (0x4ba100).
    const QuickRaceOptions& chosen = quick_race().of(mode_);
    size_t first_open = track_entries_.size(), stored = track_entries_.size();
    for (track_index_ = 0; track_index_ < track_entries_.size(); ++track_index_) {
        const TrackEntry& t = track_entries_[track_index_];
        if (t.id == chosen.track && t.reverse == chosen.reverse) stored = track_index_;
        if (first_open == track_entries_.size() && !track_locked()) first_open = track_index_;
    }
    track_index_ = stored < track_entries_.size() ? stored : first_open < track_entries_.size() ? first_open : 0;
    show_track();
    show_series();
}

void FrontEndFlow::move_track(int step) {
    // The list ends on both sides (0x4bafe0).
    if (track_entries_.empty() || (step < 0 ? track_index_ == 0 : track_index_ + 1 == track_entries_.size())) {
        if (!sounds_.empty()) sounds_.pop_back();  // that of the key
        return;
    }
    track_index_ += size_t(step < 0 ? -1 : 1);
    show_track();
}

void FrontEndFlow::show_track() {
    const int o = object("Track");
    if (track_entries_.empty()) {
        player_->set_text(o, u"-");
        return;
    }
    const bool locked = track_locked();
    if (!locked) {  // only an open track is kept (0x4bb09c)
        quick_race().of(mode_).track = track_id();
        quick_race().of(mode_).reverse = reverse();
    }
    const std::u16string* name = language_.find(string_hash(track_name_label(track_id(), reverse())));
    if (!name) name = language_.find(string_hash(track_name_label(track_id())));
    player_->set_text(o, name ? *name : u"?");
    show_named(*player_, "Track_Reverse", reverse());
    show_named(*player_, "LockedIcon", locked);
    if (const int best = player_->package().find_object(kBestTimeObject); best >= 0) {
        player_->set_visible(best, !locked);  // 0x4baeb9
        player_->set_text(best, best_time_text());
    }
    show_track_length();
    const TrackInfo* info = track_info();
    if (background_ && info) show_track_map(*background_, track_id(), info->allows(RaceMode::Sprint));  // 0x4bbc90
    std::vector<std::string> icons;
    icons.reserve(track_entries_.size());
    for (const TrackEntry& t : track_entries_)
        icons.push_back((t.reverse ? "REVERSE_TRACK_" : "TRACK_") + std::to_string(t.id) + "_ICON");
    show_event_thumbs(*player_, icons, track_index_, {"track_thumb", "track_thumb_master"});
}

// Length of the track, only on sprint tracks (0x4ba6d0 to 0x4ba900).
void FrontEndFlow::show_track_length() {
    const TrackInfo* info = track_info();
    const bool sprint = info && info->allows(RaceMode::Sprint);
    show_named(*player_, "TrackLength", sprint);
    for (int n = 1; n <= 5; ++n) show_named(*player_, "Sprint_BG_" + std::to_string(n), sprint);
    if (!sprint) return;
    const bool miles = options_.settings().options.speed_in_mph;
    char number[32];
    std::snprintf(number, sizeof(number), "%3.1f", double(float(info->length_m) * (miles ? kMilesPerMetre : 0.001f)));
    std::string value = number;
    if (decimal_comma_) std::replace(value.begin(), value.end(), '.', ',');
    set_named_text(*player_, "TrackLength",
                   text_of(kLengthLabel) + u" " + widen(value) + u" " + text_of(miles ? kMiles : kKilometres));
}

// Names of the tracks chosen so far, "<empty>" for the free places (0x4b99c0).
void FrontEndFlow::show_series() {
    if (mode_ != RaceMode::SeveralTracks) return;
    const size_t races = size_t(quick_race().of(mode_).races);
    for (int n = 0; n < kSeriesSlots; ++n) {
        const std::string slot = "MultiTrack_" + std::to_string(n + 1);
        std::u16string text;
        if (size_t(n) < series_.size()) {
            const QuickRaceStage& s = series_[size_t(n)];
            const std::u16string* name = language_.find(string_hash(track_name_label(s.track, s.reverse)));
            text = name ? *name : widen(std::to_string(s.track));
        } else if (size_t(n) < races) {
            text = u"<empty>";
        }
        set_named_text(*player_, slot, text);
        player_->run_script(find_named(*player_, slot),
                            feng_hash(size_t(n) == series_.size() ? "Highlight" : "UnHighlight"));
    }
}

void FrontEndFlow::accept_track() {
    if (track_entries_.empty() || track_locked()) return;
    if (mode_ != RaceMode::SeveralTracks) {
        show(Screen::RaceOptions);
        return;
    }
    const QuickRaceOptions& o = quick_race().of(mode_);
    if (series_.size() < size_t(o.races)) series_.push_back({track_id(), reverse(), o.laps});  // 0x4b9500
    show_series();
    if (series_.size() >= size_t(o.races)) open_question(Question::Series, text_of(kSeriesQuestion));
}

void FrontEndFlow::leave_track_select() {
    if (!series_.empty()) {  // Back takes the last track away (0x4b9750)
        series_.pop_back();
        show_series();
        return;
    }
    save_ = true;
    show(mode_ == RaceMode::SeveralTracks ? Screen::RaceOptions
         : cars_.empty()                  ? Screen::ModeSelect
                                          : Screen::CarSelect);
}

void FrontEndFlow::start_quick_race() {
    RaceRequest r;
    r.mode = mode_;
    r.track_id = track_id();
    r.reverse = reverse();
    r.car = car();
    r.levels = levels_;
    r.options = quick_race().of(mode_);
    if (const Career* c = career_.career()) {
        const auto ride = c->garage().rides.find(car());
        if (ride != c->garage().rides.end()) r.parts = ride->second;
    }
    if (mode_ == RaceMode::SeveralTracks && !series_.empty()) {
        r.series = series_;
        r.track_id = series_.front().track;
        r.reverse = series_.front().reverse;
    }
    log_line("Frontend: Rennen Modus %d, Strecke %d%s, Auto %s, %d Runden, Können %d, Verkehr %d, Gummiband %d",
             int(mode_), r.track_id, r.reverse ? " rückwärts" : "", r.car.c_str(), r.options.laps, r.options.skill,
             r.options.traffic, int(r.options.catch_up));
    save_ = true;
    request_ = std::move(r);
}

// MU_QuickRaceOptions_PC.fng: rows from the top (0x4b8e60), the rest of the five stays hidden.
void FrontEndFlow::setup_race_options() {
    const int rows = int(quick_race_rows(mode_).size());
    for (int n = 1; n <= kOptionSlots; ++n) {
        const bool used = n <= rows;
        const int button = find_named(*player_, option_name(n, "Text"));
        player_->set_visible(button, used);
        player_->set_enabled(button, used);
        for (const char* part : {"TextString", "Data"}) show_named(*player_, option_name(n, part), used);
        for (const char* part : {"_arrow_L", "_arrow_R"})
            show_named(*player_, "option" + std::to_string(n) + part, used);
    }
    show_race_options();
    focus_race_option(find_named(*player_, option_name(1, "Text")));
}

void FrontEndFlow::focus_race_option(int button) {
    const int before = player_->focus();
    player_->set_focus(button);
    if (button == before) return;
    send_along(*player_, before, message::Unhighlight);
    send_along(*player_, button, message::Highlight);
}

void FrontEndFlow::move_race_option(int dy) {
    const int before = player_->focus();
    if (!player_->move_focus(0, dy)) return;
    send_along(*player_, before, message::Unhighlight);
    send_along(*player_, player_->focus(), message::Highlight);
}

void FrontEndFlow::show_race_options() {
    const QuickRaceOptions& o = quick_race().of(mode_);
    int n = 0;
    for (const QuickRaceRow row : quick_race_rows(mode_)) {
        ++n;
        player_->set_label(find_named(*player_, option_name(n, "TextString")), row_label(row));
        const int value = find_named(*player_, option_name(n, "Data"));
        switch (row) {
            case QuickRaceRow::Laps:
                player_->set_text(value, widen(std::to_string(o.laps)));
                break;
            case QuickRaceRow::Races:
                player_->set_text(value, widen(std::to_string(o.races)));
                break;
            case QuickRaceRow::CatchUp:
                player_->set_label(value, o.catch_up ? kOn : kOff);
                break;
            case QuickRaceRow::Traffic:
                player_->set_label(value, kTrafficLabels[o.traffic]);
                break;
            case QuickRaceRow::Skill:
                player_->set_label(value, kSkillLabels[o.skill]);
                break;
        }
    }
}

void FrontEndFlow::step_race_option(int step) {
    const std::vector<QuickRaceRow>& rows = quick_race_rows(mode_);
    for (int n = 1; n <= int(rows.size()); ++n) {
        if (player_->focus() != find_named(*player_, option_name(n, "Text"))) continue;
        step_quick_race_row(quick_race().of(mode_), rows[size_t(n - 1)], step);
        send_along(*player_, player_->focus(), step < 0 ? kLeft : kRight);
        show_race_options();
        return;
    }
    if (!sounds_.empty()) sounds_.pop_back();  // on "Accept" there is nothing to change
}

// The arrows of a row change its value, a click on a row or on "Accept" starts the race like the key (0x4eff20).
std::optional<MenuKey> FrontEndFlow::point_race_options(const MenuMouse& mouse) {
    for (int n = 1; n <= int(quick_race_rows(mode_).size()); ++n) {
        for (const MenuKey key : {MenuKey::Left, MenuKey::Right}) {
            const char* side = key == MenuKey::Left ? "_arrow_L_button" : "_arrow_R_button";
            if (!mouse.in_rect(*player_, "option" + std::to_string(n) + side)) continue;  // never drawn
            focus_race_option(find_named(*player_, option_name(n, "Text")));
            return mouse.clicked() ? std::optional(key) : std::nullopt;
        }
    }
    const int button = mouse.button(*player_);
    if (button < 0) return std::nullopt;
    focus_race_option(button);
    return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
}

// Best time or drift points of the chosen track, 0x4bab90 to 0x4bafc8: the record of the profile, without one the value
// of the track table.
std::u16string FrontEndFlow::best_time_text() const {
    const TrackInfo* track = track_info();
    if (!track) return {};
    const Career* c = career_.career();
    const std::optional<RaceRecord> record = c ? c->records().shown(track->id, reverse()) : std::nullopt;
    if (track->allows(RaceMode::Drift)) {
        const int laps = record ? record->laps : kDefaultDriftLaps;
        const int points = record ? record->value : track->default_points[reverse() ? 1 : 0];
        return text_of(kPointsLabel) + widen(" " + std::to_string(points) + " (" + std::to_string(laps) + " ") +
               text_of(laps == 1 ? kLapLabel : kLapsLabel) + u")";
    }
    const int ticks = record ? record->value : track->default_lap_ticks[reverse() ? 1 : 0];
    return text_of(kBestTimeLabel) + u" " + widen(format_record_time(ticks));
}

}  // namespace nfsu::frontend
