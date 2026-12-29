#pragma once
// Drift-Wertung wie DriftManager 0x43dc40..0x43f160 mit dem Driftposten der Stil-Tabelle (StyleItem 0x436070..
// 0x436940, Zeile 0 von Chunk 0x34a07). Ohne Grafik: RaceSimulation füttert je Bild einen DriftFrame.
// Formeln, Konstanten und Belege: docs/drift/.
//
// Je Bild wie 0x430b14..0x430b82: Kollision erfassen (0x43fbb0), DriftManager::Update 0x43e310 (Rückwärts,
// Intensität, Multiplikator, Bonusbelag, Kollision, Rangliste), dann der Driftposten (0x436940).
// Die Zusatzposten 1..10 (Bonusbelag, Wand, Pendeln, Meilensteine) gehen nur in die Stil-Summe und nicht in die
// Rangliste; sie führt game/style_points mit den Werten aus gaining(), bonus() und hit().
// Nicht nachgebaut: die zweite Zählung 0x42f650; Online.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/track_data.h"
#include "game/style_points.h"

namespace nfsu {

struct RacerAiTuning;

struct DriftFrame {
    float dt = 0;
    double now = 0;           // Uhr in s (steigt, auch im Countdown)
    float speed = 0;          // car+0x3d4
    float forward_speed = 0;  // car+0x3d0
    float slip = 0;           // rad (0x464ea0: 0 unter 1 m/s vorwärts)
    float yaw_rate = 0;       // car+0xd0 +8
    float progress = 0;       // Runden plus Rundenanteil ([car+0x1c]+0x14)
    int lap = 0;              // [car+0x1c]+9
    bool wrong_way = false;   // Player+0x4ac
    int bonus_wheels = 0;     // Räder auf Belag 3
    float top_speed = 0;      // theoretische Höchstgeschwindigkeit (0x580240)
    float impact = 0;         // größter Stoß des Bilds (Ereignis +0x60)
    bool wall = false;        // Stoß an der Strecke (Kollisionsart 3, vermutet)
    float x = 0, y = 0;       // Lage für die Zonen Typ 6 (car+0x800)
    bool finished = false;    // Player+0x58
};

struct DriftScore {
    std::string name;
    int id = 0;  // Spieler 0, Wertungsgegner 100 + j
    bool human = false;
    float points = 0;
};

class DriftScoring {
public:
    static constexpr int kDriftZone = 6;  // Zonentyp der Gegnerwertung

    // perf_class: RideInfo+0x424 (0 schnellste), perf_measure: RideInfo+0x428, difficulty 0..2. zones: alle Zonen
    // der Strecke, direction: Auswahl der Zonen (0 vorwärts, 1 rückwärts). Gegner bekommen die Namen aus names.
    DriftScoring(const StyleItemDesc& drift, const RacerAiTuning& tuning, int perf_class, float perf_measure,
                 int difficulty, const std::vector<TrackZone>& zones, int direction, std::vector<std::string> names,
                 uint32_t seed, const std::vector<int>& skills = {}, float event_factor = 1.0f);

    // Race between games: the board has the other players instead of the scoring opponents (0x43de90), and their
    // points come from their games. The id of a player is his racer.
    void set_players(const std::vector<std::string>& others);
    void set_points(int id, float points);

    void update(const DriftFrame& f);

    int multiplier() const { return mult_; }             // +0x18, 1..5
    int next_threshold() const { return threshold_; }    // +0x1c, 0 bei x5
    bool losing_multiplier() const { return losing_; }   // +0x12
    bool too_slow_to_gain() const { return too_slow_; }  // +0x13
    float current() const { return item_.current; }      // laufende Driftpunkte
    float total() const { return item_.total; }          // gutgeschriebene Driftpunkte (Rangliste)
    bool valid() const { return item_.state == kValid; }
    bool dropped() const { return item_.state == kDropped; }  // for one step only
    // Drifts lost in a contact or at the finish so far. A drift that ends too early to count is none of them.
    int broken() const { return broken_; }
    float best() const { return best_; }                  // beste Einzeldrift (+0x30)
    float reset_countdown() const { return countdown_; }  // +0x28, -1 ohne
    bool take_reset_request();
    // Für die Zusatzposten der Style-Punkte, Stand des letzten update.
    bool gaining() const { return gaining_; }  // die Drift bekam Punkte
    int bonus() const { return bonus_; }       // +0x14: Räder auf dem Bonusbelag, sonst 1
    float hit() const { return hit_; }         // Stoß über 5, der die Drift bricht, sonst 0
    bool hit_wall() const { return hit_wall_; }
    // Rangliste, absteigend nach Punkten; Platz des Spielers 1..n.
    const std::vector<DriftScore>& leaderboard() const { return board_; }
    int player_place() const;

private:
    enum State { kValid = 0, kRunning = 1, kReady = 2, kBanked = 3, kDropped = 4 };
    struct Item {
        int state = kReady;
        int level = 1;
        float current = 0, acc = 0, total = 0, strength = 0;
        double last = -1e9, start = 0;
        bool hold = false;  // +0x34: Anzeige behält den Stand ein Bild (Finish mit Merker 0x436b40)
    };
    struct Opponent {
        int id = 0;
        float lo = 0, hi = 0, r = 0;
    };
    struct Zone {
        TrackZone zone;
        int counter = 0;  // +0x1a
    };

    float intensity(const DriftFrame& f);
    int calc_multiplier(const DriftFrame& f);
    void update_reverse(const DriftFrame& f);
    float collision_intensity(const DriftFrame& f);
    void update_leaderboard(const DriftFrame& f);
    void update_item(const DriftFrame& f);
    float item_step(float dt);
    void break_item();

    StyleItemDesc desc_;
    int k_ = 3;
    int mult_ = 1, threshold_ = 0;
    bool losing_ = false, too_slow_ = false;
    double mult_time_ = -1;     // +0x20, < 0 läuft nicht
    double reverse_time_ = -1;  // +0x24
    float countdown_ = -1;      // +0x28
    float max_progress_ = 0;    // +0x54
    bool reset_request_ = false;
    double collision_time_ = -1;
    float collision_strength_ = 0;
    bool collision_wall_ = false;
    bool collision_lock_ = false;  // +0x11
    bool gaining_ = false;
    int bonus_ = 1;
    float hit_ = 0;
    bool hit_wall_ = false;
    Item item_;
    int broken_ = 0;
    float best_ = 0;
    float opponent_scale_ = 1;  // E * P
    std::vector<Opponent> opponents_;
    std::vector<Zone> zones_;
    std::vector<DriftScore> board_;
};

}  // namespace nfsu
