#include "hud/hud_model.h"

#include <cstdio>

#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "hud/hud_formulas.h"

namespace nfsu::hud {
namespace {

std::string fmt(const char* f, int v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), f, v);
    return buf;
}

constexpr float kTick = 0.00025f;  // 0x6cca38

}  // namespace

void apply_hud_options(const GameOptions& o, HudSettings& s) {
    // Player +0x30, set from the options in 0x4b47a0; 0x4 follows the choice of the split time (0x4bff40).
    s.features = (o.hud_score ? 0x400u : 0u) | (o.hud_lap_info ? 0x100u : 0u) | (o.hud_gauges ? 0x40u : 0u) |
                 (o.hud_position ? 0x10u : 0u) | (o.split_time != SplitTimeMode::Off ? 0x4u : 0u);
    s.split_time = o.split_time;
    s.saved_map_mode = int(o.track_map);
    s.leader_board = o.hud_leader_board;
    s.drag_track_line = o.drag_track_line;
}

HudMask compute_hud_mask(const HudState& s, const HudSettings& set) {
    HudMask m;
    if (s.race_over) {
        // 0x42e620: Player +0x58 gesetzt und Spielzustand 4: 0x40004 (Rennende-Meldung), ohne Wrong-Way-Bit.
        m.lo = 0x40004;
    } else {
        // Fall Player +0x20 == 0 (normales Rennen).
        uint32_t lo = 0x140000;
        if (set.saved_map_mode != 6 || (s.drag && set.drag_track_line)) lo |= 1;  // Karte, Modus aus 0x78a3f6
        const uint32_t f = set.features;
        if (f & 0x100) lo |= 0x508;  // Rundenzähler
        if (f & 0x4) lo |= 0x80;     // Zwischenzeit
        if (f & 0x10) lo |= 0x200;   // Platz
        if (set.rear_view) lo |= 0x1000;
        // Style points: "Score", player switch 0x400 (0x42ea07).
        if ((f & 0x400) && s.style && !s.free_run) lo |= 0x20000;  // 0x42ea17
        // Drag: keine Runden und keine Zwischenzeit.
        if (s.drag) lo &= ~0x588u;
        // Allein auf der Strecke (Fahrerzahl 1) und kein Drift: kein Platz.
        if (s.racers <= 1 && !s.drift) lo &= ~0x200u;
        // Leaderboard (0x42e945..0x42e986): option 0x78a3f9 and Player+0x30 & 0x200, no time limit, no free run, no
        // drag.
        const bool limited = s.time_limit_ticks != kNoTime && s.time_limit_ticks != 0x7fffffff;
        if (set.leader_board && !s.board.empty() && !limited && !s.free_run && !s.drag) lo |= 0x800000;
        // Tacho: Player::GetGaugeMode 0x42ebb0 liefert 0x40 in den Kameraansichten 1, 0x11, 0x13..0x16
        // (hier angenommen); dann hi = 0x40000 (Nitro).
        if (f & 0x40) {
            lo |= 0x40;
            m.hi = 0x40000;
            if (s.drift) lo |= 0x80000000u;  // IsDriftMode 0x41f600: HudSpeedTrapDrift
            if (s.drag) lo |= 0x20000000u;   // 0x42e70f: Motorhitze
        }
        lo |= 0x4000;  // Falschfahrt (0x42eb34 ff.)
        // Two players (0x42ea29, 0x42eb34): style only in drift, no 0x100000, the lower player without the map.
        if (set.split_player != 0) {
            if (!s.drift) lo &= ~0x20000u;
            lo &= ~0x100000u;
            if (set.split_player == 2) lo &= ~1u;
        }
        m.lo = lo;
    }
    if (set.countdown_widget) m.hi |= 0x20000;  // DAT_00700e8c == 0
    return m;
}

int HudModel::reg(Widget& w, const char* name) {
    return reg_hash(w, frontend::feng_hash(name));
}

int HudModel::reg_hash(Widget& w, uint32_t hash) {
    const int o = screen_.find_hash(hash);
    if (o >= 0) w.objects.push_back(o);
    return o;
}

HudModel::HudModel(const frontend::FengPackage& package, const HudSettings& settings)
    : screen_(package), settings_(settings) {
    // HudManager 0x4a8e40: ohne Drag erst alle Objekte des Pakets unsichtbar (0x4f6a10 mit 0).
    for (size_t i = 0; i < screen_.object_count(); ++i) screen_.set_visible(int(i), false);

    // HudTach 0x4a03d0 (Einzelspieler: Shift_light statt PulseGreen-Variante)
    tach_.mask_lo = 0x10000060;
    needle_ = reg(tach_, "3rdPersonNeedle");
    dial_ = reg(tach_, "3rdPersonTach");
    rpm_fill_ = reg(tach_, "rpm_fill");
    speed_ = reg(tach_, "3rdPersonSpeed");
    units_ = reg(tach_, "3rdPersonSpeedUnits");
    reg(tach_, "3rdPersonShiftUp");
    gear_ = reg(tach_, "3rdPersonGear");
    for (const char* n : {"OptimalRPM", "GearBkg", "PerfectShift", "MissedShift"}) reg(tach_, n);
    redline_ = reg(tach_, "Redline");
    shift_light_ = reg(tach_, "Shift_light");
    for (int i = 1; i <= 10; ++i) reg(tach_, fmt("RPM_%d", i).c_str());
    rpm_bar_ = reg(tach_, "RPM_bar");
    rpm_bar_left_ = reg(tach_, "RPM45Corner_Left");
    rpm_bar_right_ = reg(tach_, "RPM45Corner_Right");
    reg(tach_, "Shift_light_back");

    // HudTurbo 0x4a1290
    turbo_.mask_lo = 0x10000060;
    for (const char* n : {"3rdperson_Turbofill", "3rdperson_Turbolines", "3rdperson_TurboDial", "3rdperson_TurboRed_1",
                          "3rdperson_TurboRed_2", "TurboPSI", "TurboPSI_2", "TurboPlus", "TurboMinus"}) {
        const int o = reg(turbo_, n);
        if (o >= 0) turbo_parts_.push_back(o);
    }
    turbo_dial_ = screen_.find("3rdperson_TurboDial");

    // HudPosition 0x4a00c0
    position_.mask_lo = 0x200;
    pos_number_ = reg(position_, "RacePositionNumber");
    pos_nth_ = reg(position_, "RacePositionNth");
    pos_racers_ = reg(position_, "NumberRacers");
    race_time_ = reg(position_, "RaceTime");
    reg(position_, "TimeText");
    reg(position_, "PositionBacking");

    // HudNos 0x4a5ca0
    nos_.mask_hi = 0x40000;
    reg(nos_, "nos_lines");
    reg(nos_, "nos_fill");
    nos_text_ = reg(nos_, "SR_NOS_Text");
    for (int i = 1; i <= 6; ++i) nos_bars6_[i - 1] = reg(nos_, fmt("NOS_bar_6_%d", i).c_str());
    if (nos_bars6_[0] >= 0) nos_color_ = screen_.color(nos_bars6_[0]);
    for (int i = 1; i <= 4; ++i) reg(nos_, fmt("NOS_bar_4_%d", i).c_str());
    for (int i = 1; i <= 2; ++i) reg(nos_, fmt("NOS_bar_2_%d", i).c_str());

    // HudLapCounter 0x4a1580
    laps_.mask_lo = 0x508;
    lap_number_ = reg(laps_, "LapNumber");
    lap_total_ = reg(laps_, "NumberLaps");
    best_lap_ = reg(laps_, "BestLapTime");
    current_lap_ = reg(laps_, "CurrentLapTime");
    for (const char* n : {"BestLapTimeText", "CurrentLapTimeText", "LapText"}) reg(laps_, n);
    for (int i = 1; i <= 8; ++i)
        if (reg(laps_, fmt("LapCounterBacking_%d", i).c_str()) < 0) break;

    // HudWrongWay 0x4a3ba0
    wrong_way_.mask_lo = 0x4000;
    ww_text_ = reg(wrong_way_, "WrongWayText");
    ww_image_ = reg(wrong_way_, "WrongWayImage");
    ww_countdown_ = reg(wrong_way_, "WrongWay_CountDown");

    // HudRaceOver 0x4a7c90
    race_over_.mask_lo = 4;
    ro_message_ = reg(race_over_, "RaceOverMessage");
    ro_backing_ = reg(race_over_, "RaceOverBacking");
    for (const char* n : {"TopVignette", "TopVignetteLine", "BottomVignette", "BottomVignetteLine"}) reg(race_over_, n);

    // HudTimedMessage 0x4a7f90: Objekt-Hash 0x2da220aa = "321_Go"
    countdown_.mask_hi = 0x20000;
    countdown_text_ = reg_hash(countdown_, 0x2da220aa);

    // Nur registriert (Inhalt nicht nachgebaut), damit die Masken sie wie im Spiel schalten.
    track_map_.mask_lo = 1;
    for (const char* n : {"track_map_placeholder", "TrackMapStart", "TrackMapFinish"}) reg(track_map_, n);
    split_.mask_lo = 0x80;
    split_text_ = reg(split_, "SplitTimeText");
    leaderboard_.mask_lo = 0x800000;
    for (int i = 1; i <= 4; ++i) {
        BoardLine& line = board_lines_[size_t(i - 1)];
        line.data = reg(leaderboard_, fmt("LBData_%d", i).c_str());
        line.text_backing = reg(leaderboard_, fmt("LBTextBacking_%d", i).c_str());
        line.place = reg(leaderboard_, fmt("LeaderText_%d", i).c_str());
        line.backing = reg(leaderboard_, fmt("LBBacking_%d", i).c_str());
    }
    style_.mask_lo = 0x20000;
    style_title_ = reg(style_, "Style_Points_Title");
    style_total_ = reg(style_, "SP_DATA");
    style_point_ = reg(style_, "SP_Trick_Point");
    style_type_ = reg(style_, "SP_Trick_Type");
    for (const char* n : {"Style_Point_Backing", "Style_Point_Backing_02"}) reg(style_, n);
    if (style_point_ >= 0) style_color_ = screen_.color(style_point_);
    screen_.set_text(style_total_, "0");

    // HudSpeedTrapDrift 0x4a6f10 (Objektnamen aus dem Konstruktor, Caliko06-Klon und Abbild).
    drift_.mask_lo = 0x80000000u;
    driftometer_ = reg(drift_, "3rdperson_driftometer");
    for (const char* n : {"3rdperson_DriftAngle_Filler", "3rdperson_DriftAngle_Meter", "3rdperson_Angle_degrees",
                          "90Degrees", "45Degrees", "0Degrees", "Angle_degrees"})
        reg(drift_, n);
    drift_angle_ = reg(drift_, "Angle_Indicator_DATA");
    drift_total_ = reg(drift_, "SP_DRIFT_TOTAL");
    drift_total_title_ = reg(drift_, "Style_TotalDrift_Title");
    drift_trick2_ = reg(drift_, "SP_Trick_Point_02");
    drift_mult_ = reg(drift_, "drift_multiplier_text");
    drift_gate_ = reg(drift_, "SpeedTrap_Speed_DATA");
    drift_next_ = reg(drift_, "NextSpeeed_Trap_Indicator");
    drift_slow_ = reg(drift_, "SlowMessage");
    drift_comment_ = reg(drift_, "Comment_DATA");
    drift_points_ = reg(drift_, "SP_Drift_Point");
    drift_title_ = reg(drift_, "SP_Drift_Title");

    // Eigene Abweichung im Drag: auch dort erst alles unsichtbar (das Spiel lässt es), weil nicht jedes Widget des
    // Drag-Pakets nachgebaut ist.
    if (settings_.drag) build_drag();

    // HudManager 0x4a8e40 endet mit SetFlags(0xffffffff, 0) und SetFlags(0, 0).
    set_flags({0xffffffffu, 0});
    set_flags({0, 0});
}

void HudModel::choose_tach_faces(float max_rpm, float redline_rpm, const std::function<bool(uint32_t)>& has_texture) {
    TachFaces f = tach_faces(max_rpm, redline_rpm);
    if (settings_.drag)  // eigene Zifferblätter 3RDPERSONDRAG_* mit denselben Schwellen (aus den Texturnamen gefolgert)
        for (std::string* n : {&f.lines, &f.red})
            if (!n->empty()) n->replace(0, 10, "3RDPERSONDRAG_");
    const uint32_t lines = string_hash(f.lines);
    tach_face_missing_ = !has_texture(lines);
    if (!tach_face_missing_) screen_.set_texture(dial_, lines);
    if (!f.red.empty()) screen_.set_texture(redline_, string_hash(f.red));
}

void HudModel::set_widget_visible(const Widget& w, const HudMask& m) {
    // HudWidget::SetVisible 0x49fec0
    const bool on = w.active(m);
    for (int o : w.objects) {
        if (on)
            screen_.show_widget_object(o);
        else
            screen_.set_visible(o, false);
    }
}

void HudModel::set_flags(const HudMask& in) {
    HudMask m = in;
    m.lo &= 0xfdfbffffu;  // 0x4a9540: Bits 0x2000000 und 0x40000 fallen weg
    const uint32_t changed_lo = mask_.lo ^ m.lo, changed_hi = mask_.hi ^ m.hi;
    if (changed_lo & 0x40) {
        set_widget_visible(tach_, m);
        set_widget_visible(turbo_, m);
    }
    if (changed_lo & 0x200) set_widget_visible(position_, m);
    if (changed_hi & 0x40000) set_widget_visible(nos_, m);
    if (changed_lo & 4) set_widget_visible(race_over_, m);
    if (changed_lo & 1) set_widget_visible(track_map_, m);
    if (changed_lo & 0x400) set_widget_visible(laps_, m);
    if (changed_lo & 0x800000) set_widget_visible(leaderboard_, m);
    if (changed_lo & 0x80) set_widget_visible(split_, m);
    if (changed_lo & 0x20000) set_widget_visible(style_, m);
    if (changed_lo & 0x80000000u) set_widget_visible(drift_, m);
    if (changed_lo & 0x20000000u) set_widget_visible(heat_, m);
    if (changed_lo & 0x4000) set_widget_visible(wrong_way_, m);
    if (changed_hi & 0x20000) set_widget_visible(countdown_, m);
    mask_ = m;
}

void HudModel::update(const HudState& s, float dt_seconds) {
    const HudMask m = compute_hud_mask(s, settings_);
    // Player::UpdateFrame 0x430b90: SetHudFlags nur bei Änderung, dann HudManager::Update 0x4a9440.
    if (!mask_valid_ || (m.lo & 0xfdfbffffu) != mask_.lo || m.hi != mask_.hi) {
        set_flags(m);
        mask_valid_ = true;
    }
    if (tach_.active(mask_)) update_tach(s);
    if (turbo_.active(mask_)) update_turbo(s);
    if (settings_.drag && tach_.active(mask_)) update_drag(s);
    if (position_.active(mask_)) update_position(s);
    if (nos_.active(mask_)) update_nos(s);
    if (drift_.active(mask_)) update_drift(s, dt_seconds);
    if (leaderboard_.active(mask_)) update_leaderboard(s);
    update_split(s);
    if (race_over_.active(mask_)) update_race_over(s);
    if (laps_.active(mask_)) update_laps(s);
    if (wrong_way_.active(mask_)) update_wrong_way(s);
    if (countdown_.active(mask_)) update_countdown(s);
    if (style_.active(mask_)) update_style(s, dt_seconds);
    screen_.update(dt_seconds * 1000.0f);
}

// HudStylePoints::Update 0x4a83c0 mit der Warteschlange aus 0x4a85e0 und dem Text aus 0x4a87b0: oben die Summe,
// darunter eine Meldung nach der anderen, einmalige Posten vor laufenden. Eine Meldung bleibt 1 s (0x6b6b78) stehen,
// 0.5 s (0x6b6b74), wenn weitere warten.
void HudModel::update_style(const HudState& s, float dt) {
    if (s.style_total != style_total_shown_) {
        style_total_shown_ = s.style_total;
        screen_.set_text(style_total_, fmt("%d", s.style_total));
        screen_.run_script(style_total_, "Highlight");
        screen_.run_script(style_title_, "Highlight");
    }
    for (const HudState::StyleNote& n : s.style_notes) {
        if (n.points == 0) continue;
        bool known = false;
        for (StyleEntry& e : style_queue_) {
            if (e.note.item != n.item) continue;
            const int level = e.note.level;
            e.note = n;
            if (n.banked) e.note.level = level;
            e.shown = 0;
            known = true;
            break;
        }
        if (known) continue;
        // Abzüge drängen sich vor.
        style_queue_.insert(n.points < 0 ? style_queue_.begin() : style_queue_.end(), StyleEntry{n, 0});
    }
    screen_.set_visible(style_point_, !style_queue_.empty());
    screen_.set_visible(style_type_, !style_queue_.empty());
    if (style_queue_.empty()) return;
    size_t at = 0;
    while (at < style_queue_.size() && style_queue_[at].note.continuous) ++at;
    if (at == style_queue_.size()) at = 0;
    StyleEntry& e = style_queue_[at];
    const bool bad = e.note.dropped || e.note.points < 0;
    std::string text = fmt(bad ? "%d" : "+%d", e.note.points);
    if (e.note.level > 1) text += fmt("x%d", e.note.level);
    screen_.set_text(style_point_, text);
    screen_.set_color(style_point_, bad ? 0xff800000 : style_color_);
    screen_.set_color(style_type_, bad ? 0xff800000 : style_color_);
    screen_.set_label(style_type_, e.note.name);
    e.shown += dt;
    if (e.shown > (style_queue_.size() > 1 ? 0.5f : 1.0f)) style_queue_.erase(style_queue_.begin() + long(at));
}

void HudModel::update_tach(const HudState& s) {
    // HudTach::Update 0x4a0f50
    screen_.set_label(units_, s.metric ? 0x8569a25f : 0x8569ab44);  // Sprachtext km/h bzw. mph
    screen_.set_text(speed_, fmt("%3d", speed_display(s.speed, s.metric)));
    screen_.set_rotation_z(needle_, tach_needle_degrees(s.rpm, s.max_rpm));  // Einzelspieler (0x78a320 == 1)
    const int game_gear = game_gear_from(s.gear);
    screen_.set_text(gear_, std::string(1, gear_char(game_gear)));
    screen_.set_color(gear_, s.shift_pending ? 0xff0080c0u : 0xffff8040u);
    // Im Drag steuert update_drag das Schaltlicht mit dem eigenen Fenster.
    if (!settings_.drag)
        screen_.set_visible(shift_light_,
                            shift_light_on(s.rpm, s.shift_up_rpm, s.shift_class, game_gear, s.shift_light_mode));
    if (settings_.split_player != 0) update_rpm_bar(s);
    if (tach_face_missing_) {
        screen_.set_visible(dial_, false);
        screen_.set_visible(redline_, false);
    }
}

// Two players have no needle: a bar grows with the revs and carries its right corner along (0x4a1064). It starts at
// the right edge of the left corner, ends at 251 at the redline of the engine and never gets wider than 280.
void HudModel::update_rpm_bar(const HudState& s) {
    if (rpm_bar_ < 0 || rpm_bar_left_ < 0 || rpm_bar_right_ < 0 || s.max_rpm <= 0) return;
    using frontend::data_offset::Position, frontend::data_offset::Size;
    const frontend::ObjectData corner = screen_.data(rpm_bar_left_), bar = screen_.data(rpm_bar_),
                               end = screen_.data(rpm_bar_right_);
    const float edge = corner.f(Position) + corner.f(Size) * 0.5f;
    const float width = (std::min)((251.0f - edge) / s.max_rpm * s.rpm, 280.0f);
    const float left = bar.f(Position) - bar.f(Size) * 0.5f;
    screen_.set_size(rpm_bar_, width, bar.f(Size + 1));
    screen_.set_position_x(rpm_bar_, left + width * 0.5f);
    screen_.set_position_x(rpm_bar_right_, left + width + end.f(Size) * 0.5f);
}

void HudModel::update_turbo(const HudState& s) {
    // HudTurbo::Update 0x4a13a0: Teile ein/aus (0x4a14d0, Bedingung vermutet: Auto hat Turbo), Nadel 30..219.
    for (int o : turbo_parts_) screen_.set_visible(o, s.has_turbo);
    if (s.has_turbo) screen_.set_rotation_z(turbo_dial_, turbo_needle_degrees(s.turbo_boost));
}

void HudModel::update_position(const HudState& s) {
    // HudPosition::Update 0x4a01a0 (offline)
    screen_.set_text(pos_number_, fmt("%d", s.position));
    screen_.set_label(pos_nth_, position_suffix_hash(s.position));
    screen_.set_text(pos_racers_, fmt("/%d", s.racers));
    if (s.finished) finish_hold_ = s.clock_ticks;  // racer+0x1c -> +0xd
    if (float(s.clock_ticks - finish_hold_) * kTick >= 3.0f) shown_race_ticks_ = s.race_ticks;
    screen_.set_text(race_time_, format_race_time(shown_race_ticks_, 0, settings_.time_style));
}

// HudSpeedTrapDrift::Update 0x4a7660 (Regeln docs/drift/punkte-rennablauf-hud.md Abschnitt 6).
void HudModel::update_drift(const HudState& s, float dt) {
    screen_.set_rotation_z(driftometer_, s.drift_angle + 90.0f);
    screen_.set_text(drift_angle_, fmt("%d", int(s.drift_angle)));
    screen_.set_visible(drift_trick2_, false);
    update_milestone(s);
    // Multiplikator "X%d", Highlight beim Steigen (0x4a7990).
    screen_.set_text(drift_mult_, fmt("X%d", s.drift_multiplier));
    if (s.drift_multiplier > drift_mult_shown_) screen_.run_script(drift_mult_, "Highlight");
    drift_mult_shown_ = s.drift_multiplier;
    // Schwelle +0x1c, bei x5 "----"; unter der Schwelle blinkt sie gelb/rot, Takt min(0.5, N / c * 0.05) s.
    const int n = s.drift_threshold, c = s.drift_current;
    screen_.set_text(drift_gate_, n > 0 ? fmt("%d", n) : std::string("----"));
    if (c >= n) {
        screen_.set_color(drift_gate_, 0xffffff00);
    } else {
        const float period = c <= 0 ? 0.5f : std::min(0.5f, float(n) / float(c) * 0.05f);
        drift_blink_ += dt;
        if (drift_blink_ >= period) drift_blink_ = 0, drift_blink_on_ = !drift_blink_on_;
        screen_.set_color(drift_gate_, drift_blink_on_ ? 0xffffff00 : 0xff962020);
    }
    // Text-Hash 0x4bd1d224 mit m + 1 ("GAIN X%d WITH", vermutet wie der Vorgabetext), bei x5 0x7dd83946.
    if (s.drift_multiplier >= 5)
        screen_.set_label(drift_next_, 0x7dd83946);
    else
        screen_.set_text(drift_next_, fmt("GAIN X%d WITH", s.drift_multiplier + 1));
    // SlowMessage: Skript LosingMult oder TooSlowToGain, sonst unsichtbar (0x4a7b80).
    if (s.drift_losing || s.drift_too_slow) {
        screen_.set_visible(drift_slow_, true);
        const char* script = s.drift_losing ? "LosingMult" : "TooSlowToGain";
        if (!screen_.script_running(drift_slow_, script)) screen_.run_script(drift_slow_, script);
    } else {
        screen_.set_visible(drift_slow_, false);
    }
    // Gesamtsumme nur im Bild der Gutschrift, mit Highlight.
    if (s.drift_banked) {
        screen_.set_text(drift_total_, fmt("%d", s.drift_total));
        screen_.run_script(drift_total_, "Highlight");
        screen_.run_script(drift_total_title_, "Highlight");
    }
    // Laufende Drift (HudStylePoints 0x4a83c0): Zahl ohne Stufe, rot bei Verfall und noch 1 s stehen (0x6b6b78).
    // Sichtbarkeit und Farbe außerhalb dieser Fälle vermutet.
    if (s.drift_dropped) drift_red_for_ = 1.0f;
    if (drift_red_for_ > 0) {
        drift_red_for_ -= dt;
        screen_.set_color(drift_points_, 0xff800000);
    } else if (c > 0) {
        screen_.set_color(drift_points_, 0xffffffff);
        screen_.set_text(drift_points_, fmt("%d", c));
    }
    const bool show = c > 0 || drift_red_for_ > 0;
    screen_.set_visible(drift_points_, show);
    screen_.set_visible(drift_title_, show);
}

void HudModel::update_nos(const HudState& s) {
    // HudNos::Update 0x4a67a0: Text bei Nitrovorrat > 0, Balkenstufe 6 sichtbar, 4 und 2 aus.
    const bool has = s.nitro_seconds > 0.0f;
    screen_.set_visible(nos_text_, has);
    for (int o : nos_bars6_) screen_.set_visible(o, has);
    for (int i = 1; i <= 4; ++i) screen_.set_visible(screen_.find(fmt("NOS_bar_4_%d", i).c_str()), false);
    for (int i = 1; i <= 2; ++i) screen_.set_visible(screen_.find(fmt("NOS_bar_2_%d", i).c_str()), false);
    if (!has) return;
    const std::array<uint32_t, 6> colors = nitro_bar_colors(nos_color_, s.nitro_seconds, s.nitro_left);
    for (size_t i = 0; i < colors.size(); ++i) screen_.set_color(nos_bars6_[i], colors[i]);
}

void HudModel::update_laps(const HudState& s) {
    // HudLapCounter::Update 0x4a1820
    int lap = s.laps_done;
    const bool limited = s.time_limit_ticks != kNoTime && s.time_limit_ticks != 0x7fffffff;
    if ((s.open_route && !limited) || s.free_run) {  // 0x4a1874: race condition 1 only, a time trial (2) shows "1/ 1"
        screen_.set_visible(lap_total_, false);
        if (lap > 98) lap = 98;  // 0x62
        // LapText rückt rechts neben LapNumber (+10, 0x6cca94); nicht nachgebaut.
    } else {
        screen_.set_text(lap_total_, fmt("/%2d", s.laps_total));
        screen_.set_visible(lap_total_, true);
    }
    screen_.set_text(lap_number_, fmt("%2d", lap + 1));
    if (s.lap_start_ticks == kNoTime || s.lap_start_ticks == 0x7fffffff) {
        screen_.set_label(current_lap_, 0x61c9b7a2);
    } else if (limited) {
        // Time trial (0x4a1932..0x4a19ac): the time left. Nothing stops it at zero, it goes on with a minus sign.
        const int32_t left = s.lap_start_ticks - s.clock_ticks + s.time_limit_ticks;
        screen_.set_text(current_lap_, format_race_time(left, kTimeZeros, settings_.time_style));
    } else {
        if (s.finished) {
            lap_hold_ = s.clock_ticks;
            shown_lap_ticks_ = s.last_lap_ticks;
        }
        if (float(s.clock_ticks - lap_hold_) * kTick > 3.0f) shown_lap_ticks_ = s.clock_ticks - s.lap_start_ticks;
        screen_.set_text(current_lap_, format_race_time(shown_lap_ticks_, kTimeZeros, settings_.time_style));
    }
    // 0x4a1abd writes dashes for a best lap of exactly 0, which no race has: it starts as kUnsetTicks (0x4333c0).
    screen_.set_text(best_lap_, format_race_time(s.best_lap_ticks, kTimeZeros, settings_.time_style));
}

void HudModel::update_wrong_way(const HudState& s) {
    // HudWrongWay::Update 0x4a3c60 (offline): Zähler aus, Text "Wrong Way" (0x49a8afc).
    screen_.set_visible(ww_countdown_, false);
    screen_.set_label(ww_text_, 0x049a8afc);
    if (s.wrong_way) {
        if (!ww_text_on_ && !screen_.script_running(ww_text_, "FadeIn")) {
            screen_.set_visible(ww_text_, true);
            screen_.run_script(ww_text_, "FadeIn");
            ww_text_on_ = true;
        }
        if (!ww_image_on_ && !screen_.script_running(ww_image_, "FadeIn")) {
            screen_.set_visible(ww_image_, true);
            screen_.run_script(ww_image_, "FadeIn");
            ww_image_on_ = true;
        }
        if (ww_text_on_ && !screen_.script_running(ww_text_, "FadeIn") && !screen_.script_running(ww_text_, "Blink"))
            screen_.run_script(ww_text_, "Blink");
        if (ww_image_on_ && !screen_.script_running(ww_image_, "FadeIn") && !screen_.script_running(ww_image_, "Blink"))
            screen_.run_script(ww_image_, "Blink");
        return;
    }
    if (ww_text_on_ && !screen_.script_running(ww_text_, "FadeOut")) {
        screen_.run_script(ww_text_, "FadeOut");
        ww_text_on_ = false;
    }
    if (ww_image_on_ && !screen_.script_running(ww_image_, "FadeOut")) {
        screen_.run_script(ww_image_, "FadeOut");
        ww_image_on_ = false;
    }
    if (ww_text_on_) return;
    if (!screen_.script_running(ww_text_, "FadeOut")) screen_.set_visible(ww_text_, false);
    // 0x4a3ed2: das Bild hängt ebenfalls am Merker des Textes (+0x2c).
    if (ww_text_on_) return;
    if (!screen_.script_running(ww_image_, "FadeOut")) screen_.set_visible(ww_image_, false);
}

void HudModel::update_race_over(const HudState& s) {
    // HudRaceOver::Update 0x4a7d60
    if (!screen_.script_running(ro_message_, "Animate") && !ro_animated_) {
        screen_.run_script(ro_message_, "Animate");
        screen_.run_script(ro_backing_, "Animate");
        ro_animated_ = true;
    }
    if (s.race_over_label)
        screen_.set_label(ro_message_, s.race_over_label);  // Drag: ausgeschieden
    else if (s.racer_state == 3)
        screen_.set_label(ro_message_, 0xc246a543);  // "You were knocked out!" ("%s")
    else
        screen_.set_label(ro_message_, 0x1f98f615);  // "Race Over"
}

void HudModel::update_countdown(const HudState& s) {
    // HudTimedMessage::Update 0x4a8000
    const int32_t since_cd = s.countdown_begin != kNoTime ? s.clock_ticks - s.countdown_begin : -1;
    const int32_t since_start = s.race_begin != kNoTime ? s.clock_ticks - s.race_begin : -1;
    const int n = countdown_number(since_cd, since_start, s.countdown_step);
    if (n == 0) {
        screen_.set_visible(countdown_text_, false);
        return;
    }
    screen_.set_visible(countdown_text_, true);
    if (n == 4)
        screen_.set_label(countdown_text_, kCountdownGoLabel);
    else
        screen_.set_text(countdown_text_, fmt("%d", n));
    const float p = countdown_progress(since_cd, since_start, s.countdown_step);
    const uint32_t a = uint32_t(countdown_alpha(p)) & 0xff;
    screen_.set_color(countdown_text_, a << 24 | (screen_.color(countdown_text_) & 0xffffff));
    const float size = countdown_scale(p);
    screen_.set_size(countdown_text_, size, size);  // Text: Size ist der Faktor (0x4f74f0 / 0x4f7430 Typ 2)
}

}  // namespace nfsu::hud
