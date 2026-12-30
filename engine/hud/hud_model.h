#pragma once
// Logik der Rennanzeige ohne D3D: HudManager 0x4a8e40 mit seinen Widgets über dem Paket HUD_SingleRace.fng
// (Global/INGAMEB.BUN). Jedes Widget merkt sich beim Bau seine FEng-Objekte (HudWidget::RegisterString
// 0x49fdb0, HudElement::RegisterImage 0x49fe10), HudManager::SetFlags 0x4a9540 blendet sie je Maskenbit ein
// oder aus (HudWidget::SetVisible 0x49fec0), HudManager::Update 0x4a9440 schreibt die Werte.
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "config/game_options.h"
#include "hud/hud_screen.h"
#include "hud/hud_state.h"

namespace nfsu::hud {

// 64-Bit-Maske von Player::ComputeHudFlags 0x42e620 (lo = eax, hi = edx).
struct HudMask {
    uint32_t lo = 0, hi = 0;
    bool operator==(const HudMask& o) const { return lo == o.lo && hi == o.hi; }
    bool operator!=(const HudMask& o) const { return !(*this == o); }
};

// Spielerschalter Player +0x30 (Anzeigeoptionen) und Optionen, die 0x42e620 liest. Die Schalter setzt das Pausemenü
// (Gauges 0x4bf4a0: 0x40, Position 0x4bfcb0: 0x10, Lap Info 0x4bfd90: 0x100, Leader Board 0x4bfe70: 0x200,
// Split Time 0x4bff40: 0x4, Score 0x4c00a0: 0x400). At first all are on (0x4a9dd0).
struct HudSettings {
    uint32_t features = 0x400 | 0x100 | 0x40 | 0x10 | 0x4;  // Score, Runden, Tacho, Platz, Zwischenzeit
    SplitTimeMode split_time = SplitTimeMode::RaceLeader;   // Player +0x26
    bool drag_track_line = false;                           // GameOptions::drag_track_line
    int saved_map_mode = 1;                                 // 0x78a3f6, über TrackMap::SelectMode 0x42e4f0
    bool rear_view = false;                                 // 0x78a3f4 (Rückspiegel, Bit 0x1000)
    bool leader_board = true;                               // 0x78a3f9 (Rangliste, Bit 0x800000)
    bool countdown_widget = true;                           // 0x700e8c == 0 setzt hi 0x20000
    bool drift = false;                                     // Driftrennen: Paket HUD_Drift.fng
    bool drag = false;                                      // Dragrennen: Paket drag_HUD_test.fng
    TimeStyle time_style = TimeStyle::Points;               // how the language writes times
    // Split screen: 0 one player, 1 upper half (2PHudTop.fng), 2 lower half (2PHudBot.fng).
    int split_player = 0;
};

// Die Anzeigeoptionen (nfsu.ini, Pausemenü) in die Schalter der Anzeige; drift, drag und Countdown bleiben.
void apply_hud_options(const GameOptions& options, HudSettings& settings);

// Nadelwinkel des Drag-Tachos in Grad (hud_drag.cpp).
float drag_needle_degrees(float rpm, float max_rpm);

// Player::ComputeHudFlags 0x42e620 für ein Einzelrennen (Fall Player +0x20 == 0, ein Mensch, nicht online). Nach dem
// Ziel (Rennen beendet, Zustand 4) gilt der Zweig 0x40004.
HudMask compute_hud_mask(const HudState& state, const HudSettings& settings);

class HudModel {
public:
    HudModel(const frontend::FengPackage& package, const HudSettings& settings = {});

    // Ein Bild: Maske rechnen, bei Änderung SetFlags, dann die Updates, dann FEng-Skripte weiterschalten.
    void update(const HudState& state, float dt_seconds);

    const HudScreen& screen() const { return screen_; }
    HudScreen& screen() { return screen_; }
    // See HudScreen::measure_with.
    void measure_with(const std::vector<frontend::Font>* fonts, const frontend::LanguageTable* language) {
        screen_.measure_with(fonts, language);
    }
    HudMask mask() const { return mask_; }
    const HudSettings& settings() const { return settings_; }
    bool track_line_shown() const { return settings_.drag && settings_.drag_track_line; }
    // Anzeigeoptionen im laufenden Rennen ändern; wirkt beim nächsten update.
    void set_options(const GameOptions& options) {
        apply_hud_options(options, settings_);
        if (settings_.drag) place_track_line();
        mask_valid_ = false;
    }

    // Für den Bau: Zifferblatt nach dem Auto wählen (HudTach-Konstruktor 0x4a03d0 -> 0x432a30).
    // has_texture meldet, ob eine Textur mit diesem bStringHash geladen ist; fehlt das Zifferblatt,
    // blendet das Spiel 3rdPersonTach und Redline jedes Bild aus (Merker +0x98).
    void choose_tach_faces(float max_rpm, float redline_rpm, const std::function<bool(uint32_t)>& has_texture);

    struct Widget {
        uint32_t mask_lo = 0, mask_hi = 0;  // +0x10 / +0x14
        std::vector<int> objects;           // Liste ab +0
        bool active(const HudMask& m) const { return (mask_lo & m.lo) != 0 || (mask_hi & m.hi) != 0; }
    };

private:
    void set_flags(const HudMask& m);  // HudManager::SetFlags 0x4a9540
    void set_widget_visible(const Widget& w, const HudMask& m);
    int reg(Widget& w, const char* name);
    int reg_hash(Widget& w, uint32_t hash);

    void update_tach(const HudState& s);
    void update_rpm_bar(const HudState& s);  // split screen
    void update_turbo(const HudState& s);
    void update_position(const HudState& s);
    void update_nos(const HudState& s);
    void update_drift(const HudState& s, float dt);
    // hud_race_info.cpp
    void update_split(const HudState& s);        // HudSplitTime 0x4a1bf0
    void update_leaderboard(const HudState& s);  // HudLeaderboard 0x4a2b10
    void advance_board_view(int32_t now);
    void show_board_value(int object, const HudState::BoardRow& r, const HudState& s);
    void update_milestone(const HudState& s);  // 0x4a7920, 0x4a7aa0
    void update_drift_points(const HudState& s, float dt);
    void update_laps(const HudState& s);
    void update_wrong_way(const HudState& s);
    void update_race_over(const HudState& s);
    void update_countdown(const HudState& s);
    void update_style(const HudState& s, float dt);  // HudStylePoints 0x4a83c0
    void place_track_line();                         // hud_drag.cpp
    void build_drag();                               // hud_drag.cpp
    void update_drag(const HudState& s);             // HudTachDrag 0x4a4a50, HudEngineHeat 0x4a5b60

    HudScreen screen_;
    HudSettings settings_;
    HudMask mask_;
    bool mask_valid_ = false;

    // HudTach 0x4a03d0 (Maske 0x10000060)
    Widget tach_;
    int needle_ = -1, dial_ = -1, rpm_fill_ = -1, speed_ = -1, units_ = -1, gear_ = -1, redline_ = -1,
        shift_light_ = -1;
    bool tach_face_missing_ = false;  // +0x98
    // HudTurbo 0x4a1290 (Maske 0x10000060)
    Widget turbo_;
    int turbo_dial_ = -1;
    std::vector<int> turbo_parts_;
    // HudPosition 0x4a00c0 (0x200)
    Widget position_;
    int pos_number_ = -1, pos_nth_ = -1, pos_racers_ = -1, race_time_ = -1;
    int32_t finish_hold_ = 0, shown_race_ticks_ = 0;  // +0x40 / +0x44
    // HudNos 0x4a5ca0 (hi 0x40000)
    Widget nos_;
    int nos_text_ = -1;
    int nos_bars6_[6] = {-1, -1, -1, -1, -1, -1};
    uint32_t nos_color_ = 0;  // colour of NOS_bar_6_1 in the package (+0x30)
    // HudSplitTime 0x4a1b50 (0x80)
    int split_text_ = -1;
    bool split_shown_ = false;  // +0x28
    int32_t split_since_ = 0;   // +0x2c
    int split_checkpoint_ = 0, split_laps_ = 0;
    // HudLeaderboard 0x4a1f40 (0x800000)
    struct BoardLine {
        int data = -1, place = -1, backing = -1, text_backing = -1;
        int colored = -1;  // -1 none yet, 0 Init, 1 SetPlayerColor
    };
    std::array<BoardLine, 4> board_lines_;
    enum class BoardView { Main, Names, Cars };
    BoardView board_view_ = BoardView::Main;
    bool board_cars_next_ = false;  // +0x142
    bool board_clock_set_ = false;
    int32_t board_since_ = 0;  // +0x13c
    // HudLapCounter 0x4a1580 (0x508)
    Widget laps_;
    int lap_number_ = -1, lap_total_ = -1, best_lap_ = -1, current_lap_ = -1, lap_text_ = -1;
    int32_t lap_hold_ = 0, shown_lap_ticks_ = 0;  // +0x44 / +0x48
    // HudWrongWay 0x4a3ba0 (0x4000)
    Widget wrong_way_;
    int ww_text_ = -1, ww_image_ = -1, ww_countdown_ = -1;
    bool ww_text_on_ = false, ww_image_on_ = false;  // +0x2c / +0x2d
    // HudRaceOver 0x4a7c90 (4)
    Widget race_over_;
    int ro_message_ = -1, ro_backing_ = -1;
    bool ro_animated_ = false;  // +0x28
    // HudTimedMessage 0x4a7f90 (hi 0x20000): Countdown "321_Go" (Hash 0x2da220aa)
    Widget countdown_;
    int countdown_text_ = -1;
    // HudStylePoints 0x4a8200 (Widget style_, 0x20000)
    int style_total_ = -1, style_title_ = -1, style_point_ = -1, style_type_ = -1;
    uint32_t style_color_ = 0xffffffff;
    int style_total_shown_ = 0;
    struct StyleEntry {
        HudState::StyleNote note;
        float shown = 0;  // s seit der letzten Änderung auf dem Schirm
    };
    std::vector<StyleEntry> style_queue_;
    // HudTrackMap 0x4a8140 (1), weitere nur registriert und damit ausgeblendet
    int rpm_bar_ = -1, rpm_bar_left_ = -1, rpm_bar_right_ = -1;
    Widget track_map_, split_, leaderboard_, style_, heat_, drift_, smoke_;
    int driftometer_ = -1, drift_angle_ = -1, drift_total_ = -1, drift_total_title_ = -1, drift_trick2_ = -1,
        drift_mult_ = -1, drift_gate_ = -1, drift_next_ = -1, drift_slow_ = -1, drift_comment_ = -1, drift_points_ = -1,
        drift_title_ = -1;
    int drift_mult_shown_ = 1;
    bool milestone_shown_ = false;  // +0xad
    int32_t milestone_since_ = 0;   // +0xb0
    float drift_blink_ = 0;
    float drift_red_for_ = 0;  // s left of a lost drift in red
    int drift_total_shown_ = 0, drift_broken_shown_ = 0;
    bool drift_blink_on_ = true;
    // Drag (Widget heat_)
    int shift_back_ = -1, shift_message_ = -1, overheat_icon_ = -1;
    int heat_bars_[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    int shift_message_seen_ = 0;
    int shift_light_state_ = -1;  // drag::ShiftLight, -1 = noch keins
    bool over_rev_shown_ = false, overheat_blinking_ = false;
};

}  // namespace nfsu::hud
