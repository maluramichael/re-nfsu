#pragma once
// Sprung- und Crashkamera (Sonderkameras 6 JUMPVIEW und 7 JUMPVIEW2 von Player::StartSpecialCamera 0x42da40).
//
// Belegt (Dekompilat und Maschinencode):
//  - Auslöser JumpCamTrigger 0x426930, je Auto und Bild, geprüft wenn (Bildzähler + 3) % 8 == 0:
//    keine Sonderkamera läuft, kein Rad am Boden, keine Falschfahrt, Tempo > Kurve 0x7062fc(Stufe).
//    Dann Flugvorhersage 0x429cf0 über Kurve 0x706314(Stufe) Sekunden; Start, wenn die größte Höhe über
//    Kurve 0x7062cc(Stufe) und die Flugzeit über Kurve 0x7062e4(Stufe) liegt. Stufe = Optionsbyte [0x78a3fa]
//    (0x80 im normalen Spiel, 0 schaltet die Sprungkamera ab).
//  - Start (0x42da40, Modus 6): Zeitlupe 0.4 (0x6b7ab0) für 8 s (0x6b7a74), Sperre 5 s je Modus (0x6b7a88).
//  - Ende (0x426930 oben): im Crash, sobald alle 4 Räder stehen und 0.5 s (0x6b7ba4) seit dem Crash vergangen
//    sind; sonst, sobald ein Rad den Boden berührt. Danach die Verfolgerkamera (0x42ddc0 -> 0x42c670).
//  - Wechsel 6 -> 7 (Landeansicht, Mover 0x10): nach der halben vorhergesagten Flugzeit (ab 0.9 s Flug,
//    0x6cca18 / 0x6b7bb0; sonst 5 s, 0x6cc954), im Crash nach 3 s (0x6b7ba8). Wieder Zeitlupe 0.4 / 8 s.
//  - Crashkamera 0x465d00: Stoß Auto gegen Auto ab 35 (0x6b72b8) beim Spieler -> derselbe Modus 6. Ab 30
//    (0x6b72bc) gilt das Auto als verunfallt (car+0x38 = 1, car+0x4c8 = Uhr).
//
// Where the camera stands and what it shows: scene/jump_shot.
// Own rule (#3993): when a wall or the road hides the car, or the car is steeply above the eye, the camera does not
// start or ends, before that picture is shown (ChaseCamera::drop_jump). The original keeps it.
#include <cstdint>
#include <functional>
#include <vector>

#include "game/road_preview.h"
#include "scene/camera_target.h"
#include "scene/camera_view.h"
#include "scene/jump_shot.h"

namespace nfsu {

class GroundSource;
class TrackCollision;

// The road in front of a car (road_preview). Empty: no jump or crash camera here.
using RoadAhead = std::function<std::vector<RoadStep>(Vec3 position, float speed)>;

// Ergebnis der Flugvorhersage 0x429cf0.
struct FlightPrediction {
    float max_height = 0;   // größte Höhe über dem Boden (param_2)
    float flight_time = 0;  // Zeit bis zum Aufsetzen bzw. Ende der Vorschau (param_3)
    float mean_height = 0;  // Rückgabewert
};

// JumpCamPredict 0x429cf0: Wurfparabel ab dem Mittel der Radunterseiten mit g = 9.8 (0x7000ac) plus Abtrieb
// (phys+0x264 + phys+0x268) * 0.3 (0x6b7bf0) * Tempo / Masse, n = ftol(Tempo / 3 (0x6b7bec) * Vorschau)
// Stützstellen, Abbruch beim ersten Bodenkontakt. Start bei Höhe <= 0 wie im Original nicht verschoben;
// den Zeitversatz bei Start in der Luft (fStack_84) übernehme ich nicht (vermutet ein Ghidra-Lesefehler).
FlightPrediction predict_flight(const ChaseTarget& car, float lookahead, const GroundSource& ground);

// Kurven der Stufe (tTable 0x7062fc, 0x706314, 0x7062cc, 0x7062e4), x = Stufe 0..255.
float jump_speed_threshold(int level);  // 50 -> 5 m/s
float jump_lookahead(int level);        // 4 -> 0.5 s
float jump_min_height(int level);       // 2.5 -> 0.5 m
float jump_min_time(int level);         // 2.5 -> 0.5 s

class JumpCamera {
public:
    enum Mode : int { None = 0, TakeOff = 6, Landing = 7 };

    void set_level(int level) { level_ = level; }  // [0x78a3fa], 0 = aus
    int level() const { return level_; }
    void set_road(RoadAhead road) { road_ = std::move(road); }

    // Stoß gegen ein anderes Auto (0x465830 -> 0x465d00), Betrag des Impulses. Liefert true, wenn die
    // Crashkamera startet.
    bool on_vehicle_impact(float impulse, const ChaseTarget& car, const GroundSource* ground,
                           const TrackCollision* collision);

    // Je Bild mit Spielzeit dt. Gibt true zurück, wenn die Sonderkamera in diesem Bild endet.
    bool update(const ChaseTarget& car, float dt, const GroundSource* ground, const TrackCollision* collision);

    Mode mode() const { return mode_; }
    bool active() const { return mode_ != None; }
    bool crashed() const { return crashed_; }
    // Zeitlupe (RaceManager+0x2e0): 0.4 während der Sonderkamera, höchstens 8 s ab ihrem Start.
    float time_scale() const;
    // Sonderkamera sofort aus, ohne auf die Ende-Bedingungen zu warten (ChaseCamera::drop_jump).
    void stop() { mode_ = None; }
    const CameraView& view() const { return view_; }
    const FlightPrediction& last_prediction() const { return prediction_; }

private:
    bool start(Mode mode, const ChaseTarget& car, const GroundSource* ground, const TrackCollision* collision);
    void check_flight(const ChaseTarget& car, const GroundSource& ground, const TrackCollision* collision);

    int level_ = 0x80;
    Mode mode_ = None;
    float now_ = 0;
    unsigned frame_ = 0;
    float mode_started_[8] = {-1e9f, -1e9f, -1e9f, -1e9f, -1e9f, -1e9f, -1e9f, -1e9f};
    float slow_until_ = -1;
    float flight_end_ = 0;  // car+0x4c4
    bool crashed_ = false;  // car+0x38
    float crash_time_ = 0;  // car+0x4c8
    FlightPrediction prediction_;
    RoadAhead road_;
    JumpShot shot_;
    CameraView view_;
};

}  // namespace nfsu
