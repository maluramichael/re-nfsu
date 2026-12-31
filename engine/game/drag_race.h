#pragma once
// Dragrennen über der Fahrphysik: Startaufstellung, Spurwahl (DragController 0x45d800), Gegner, Ausscheiden und die
// Zahlen für HUD und Ergebnis. Eingehängt in game/race_simulation. Spezifikation: docs/module-drag.md.
// Im Drag lenkt niemand selbst: der Fahrer wählt die Spur, das Auto fährt ihr nach.
#include <cstdint>
#include <memory>
#include <vector>

#include "game/drag_lanes.h"
#include "game/drag_path.h"
#include "game/road_obstacle.h"
#include "game/route.h"
#include "game/rubber_band.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

struct DragSettings {
    int difficulty = 1;       // [0x78a3fc] 0..2
    int pedal_limit_row = 1;  // row 0..2 of the pedal limits of the opponents (0x6b7c20)
    bool career = false;      // Karriere: keine Schwierigkeitsfaktoren (0x476d97), Spieler auf der Pole
    uint32_t seed = 1;        // Startplatz-Tausch und Streuung der Gegner
};

// Ausgeschieden (HudRaceOver, Status des Teilnehmers).
constexpr int kDragBlownEngine = 6;  // "Blown Engine", Hash 0xa4c878f6
constexpr int kDragTotaled = 7;      // "Totaled!", Hash 0xe1279c38
constexpr uint32_t kBlownEngineLabel = 0xa4c878f6;
constexpr uint32_t kTotaledLabel = 0xe1279c38;

enum class CrashInto { Wall, Car, Train };

struct DragCar {
    float lane = 0;         // Zielspur als Querablage zur Route
    int held = 0;           // gehaltene Spurtaste: -1 links, +1 rechts, 0 keine
    float origin = 0;       // Spur beim Tastendruck
    int status = 0;         // 0 fährt, kDragBlownEngine, kDragTotaled
    bool totaled = false;   // hit too hard (racer+0x874), also when the engine had blown before
    bool hit_car = false;   // totaled by another car, not by a wall
    int shifts = 0;         // Hochschaltungen (UpdateLapCounts 0x433d45)
    int perfect = 0;        // davon mit Güte über 0.5
    uint32_t message = 0;   // Sprachtext der letzten Schaltmeldung
    int message_count = 0;  // zählt je Meldung hoch
    float top_speed = 0;    // m/s
    bool ai = false;
    int skill = 4;  // Können 0..9, in der Karriere je Gegner
    int last_gear = 0;
    bool missed_shift = false;  // state of Vehicle::missed_shift in the step before
    float launch_rpm = 0;       // Gegner: Drehzahl an der Linie relativ zur Anfahrdrehzahl
    float launch_gas = 0.3f;
    float change_wait = 0;
    float nitro_wait = 0;
    bool blocked = false;   // Gegner: keine Lücke voraus, er bremst
    bool stopping = false;  // opponent: waits for the train
};

// What the statistics show of a car that drives in another game.
struct DragShifts {
    float top_speed = 0;  // m/s
    int shifts = 0, perfect = 0;
};

class DragRace {
public:
    // route und walls müssen das Objekt überleben.
    DragRace(const ChunkFile& trackb, const Route& route, const TrackCollision& walls, const RacerAiTuning& tuning,
             const DragSettings& settings);

    // Startmarker-Ordnungszahl je Teilnehmer, Teilnehmer 0 ist der Spieler (Plätze 4 / 1..3, QuickRace 0x4b4610 tauscht
    // den Spieler mit einem zufälligen Teilnehmer, die Karriere stellt ihn auf Platz 1, 0x4b6300).
    static std::vector<int> grid_slots(int racers, bool career, uint32_t seed);

    // Boxes of the street props (StreetProps::obstacles) the opponents steer around. Before the first add.
    void set_props(std::vector<Box3> props) { props_ = std::move(props); }
    // Teilnehmer in der Reihenfolge des Rennens, nach Vehicle::reset auf dem Startplatz. v muss weiterleben.
    void add(Vehicle& v, bool ai, int skill);
    // Eingaben für den nächsten Physikschritt. player gilt nur ohne ai: Gas, Bremse, Handbremse, Nitro, Schalten, und
    // die Lenktasten als Spurwahl. done: im Ziel oder ausgeschieden, das Auto rollt aus.
    VehicleControls controls(size_t i, const VehicleControls& player, bool running, bool done, float dt);
    // Nach dem Physikschritt: Schaltzähler, Höchsttempo, Motorschaden.
    void after_step(size_t i, bool racing);
    // A hit on car i: totaled from 35 on, by a train from 15 on (0x465d00).
    void impact(size_t i, float impulse, CrashInto into);

    const DragCar& car(size_t i) const { return cars_.at(i); }
    void set_shifts(size_t i, const DragShifts& s) {
        cars_.at(i).top_speed = s.top_speed;
        cars_.at(i).shifts = s.shifts;
        cars_.at(i).perfect = s.perfect;
    }
    // Kopie dieses Rennens, in der Teilnehmer 0 das Auto v fährt: für Probefahrten mit der Spurwahl des Spiels
    // (autopilot/drag_planner). Das Original bleibt, wie es ist; v muss die Kopie überleben.
    DragRace with_player(Vehicle& v) const {
        DragRace copy = *this;
        copy.vehicles_.at(0) = &v;
        return copy;
    }
    // Lane a car is put back to: the one of the road next to its own (0x4264d0). An opponent may have been between two.
    float reset_lane(size_t i) const;
    const DragLanes& lanes() const { return lanes_; }
    // Own rule of the opponents: the way around walls, traffic and each other (game/drag_path). Nobody takes it for the
    // player, but tests may ask for it.
    DragWay best_way(size_t i) const;
    // The traffic the opponents avoid (own rule). It has to outlive this object.
    void set_traffic(const std::vector<ObstacleForecast>* traffic) { traffic_ = traffic; }

private:
    LaneUser lane_user(size_t i) const;
    const std::vector<ObstacleForecast>* traffic_ = nullptr;
    void choose_lane(size_t i, int key, float distance, float lateral, float look);
    void decide_way(size_t i, float dt);
    VehicleControls launch_pedals(size_t i, float dt);
    VehicleControls race_pedals(size_t i, float dt);
    float steer_to_lane(const Vehicle& v, float distance, float lane) const;
    bool reachable(const Vehicle& v, float distance, float lateral) const;

    const Route& route_;
    const TrackCollision& walls_;
    DragLanes lanes_;
    std::shared_ptr<const DragPath> path_;  // shared by the copies of with_player
    std::vector<Box3> props_;
    RacerAiTuning tuning_;
    DragSettings settings_;
    std::vector<DragCar> cars_;
    std::vector<Vehicle*> vehicles_;
    uint32_t rng_;
};

}  // namespace nfsu
