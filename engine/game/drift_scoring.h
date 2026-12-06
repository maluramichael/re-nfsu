#pragma once
// Drift-Wertung wie DriftManager 0x43dc40..0x43f160 mit dem Driftposten der Stil-Tabelle (StyleItem 0x436070..
// 0x436940, Zeile 0 von Chunk 0x34a07). Ohne Grafik: RaceSimulation füttert je Bild einen DriftFrame.
// Formeln, Konstanten und Belege: docs/module-drift.md.
//
// Je Bild wie 0x430b14..0x430b82: Kollision erfassen (0x43fbb0), DriftManager::Update 0x43e310 (Rückwärts,
// Intensität, Multiplikator, Bonusbelag, Kollision, Rangliste), dann der Driftposten (0x436940).
// Nicht nachgebaut: Zusatzposten 1..10 (Bonusbelag, Wand, Pendeln, Meilensteine), die nur in die Stil-Summe
// gehen und nicht in die Rangliste; die zweite Zählung 0x42f650; Online.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/track_data.h"

namespace nfsu {

class ChunkFile;
struct RacerAiTuning;

// Zeile einer Stil-Beschreibung (Chunk 0x34a07 in GLOBALB, 0x20 Byte je Zeile).
struct StyleItemDesc {
    bool continuous = false;  // +6
    float min_time = 0;       // +8: Mindestdauer in s
    float abort_time = 0;     // +0xc: Ende nach so langer Pause
    float limit = 0;          // +0x10: Rohsumme, ab der der Posten gilt
    float cap = 0;            // +0x14: Deckel, 0 = keiner
    float rate = 0;           // +0x18: Punkte je s und Stärke
};
// Zeile row der Stil-Beschreibungen. Wirft, wenn der Chunk fehlt.
StyleItemDesc load_style_item(const ChunkFile& globalb, int row);

struct DriftFrame {
    float dt = 0;
    double now = 0;            // Uhr in s (steigt, auch im Countdown)
    float speed = 0;           // car+0x3d4
    float forward_speed = 0;   // car+0x3d0
    float slip = 0;            // rad (0x464ea0: 0 unter 1 m/s vorwärts)
    float yaw_rate = 0;        // car+0xd0 +8
    float progress = 0;        // Runden plus Rundenanteil ([car+0x1c]+0x14)
    int lap = 0;               // [car+0x1c]+9
    bool wrong_way = false;    // Player+0x4ac
    int bonus_wheels = 0;      // Räder auf Belag 3
    float top_speed = 0;       // theoretische Höchstgeschwindigkeit (0x580240)
    float impact = 0;          // größter Stoß des Bilds (Ereignis +0x60)
    bool wall = false;         // Stoß an der Strecke (Kollisionsart 3, vermutet)
    float x = 0, y = 0;        // Lage für die Zonen Typ 6 (car+0x800)
    bool finished = false;     // Player+0x58
};

struct DriftScore {
    std::string name;
    int id = 0;          // Spieler 0, Wertungsgegner 100 + j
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
                 uint32_t seed,
                 const std::vector<int>& skills = {}, float event_factor = 1.0f);

    void update(const DriftFrame& f);

    int multiplier() const { return mult_; }             // +0x18, 1..5
    int next_threshold() const { return threshold_; }    // +0x1c, 0 bei x5
    bool losing_multiplier() const { return losing_; }   // +0x12
    bool too_slow_to_gain() const { return too_slow_; }  // +0x13
    float current() const { return item_.current; }      // laufende Driftpunkte
    float total() const { return item_.total; }          // gutgeschriebene Driftpunkte (Rangliste)
    bool valid() const { return item_.state == kValid; }
    bool banked() const { return item_.state == kBanked; }   // Bild der Gutschrift
    bool dropped() const { return item_.state == kDropped; } // Bild des Verfalls
    float best() const { return best_; }                // beste Einzeldrift (+0x30)
    float reset_countdown() const { return countdown_; } // +0x28, -1 ohne
    bool take_reset_request();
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
    Item item_;
    float best_ = 0;
    float opponent_scale_ = 1;     // E * P
    std::vector<Opponent> opponents_;
    std::vector<Zone> zones_;
    std::vector<DriftScore> board_;
};

}  // namespace nfsu
