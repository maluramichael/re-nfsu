#pragma once
// Verkehr auf den Strecken, ohne Grafik. Nachbau nach Speed.exe (Einzelnachweise in docs/module-traffic.md):
//   Anzahl und Typ    Rennaufbau 0x4b3ac0, Typ- und Lackwahl 0x57d000 / 0x57cfa0
//   Startaufstellung  entlang der Route 0x5991a0, sonst Spawnpunkt 0x598c80; Platzprüfung 0x59aa60, 0x59b1e0
//   Street rules      start 0x598c80 / 0x598fb0, moving on 0x59a2c0 (traffic_street.cpp)
//   Neu setzen        TrafficTeleporter::DoTimestep 0x598600, 0x5988c0, 0x598a50, Spawnpunkt 0x599c80 / 0x599fc0,
//                     Route 0x5999c0, Zonenabstand 0x59b3e0
//   Fahren            Zieltempo 0x583910, Hindernis 0x453920 / 0x453c60, Denktakt 0x583350
//   Junctions         0x454490 (traffic_junctions.h), crests 0x5a6bc0
// Abweichung vom Original (entschieden): Ungestört fährt jedes Auto kinematisch auf seiner Spur
// (Vehicle::glide), Fahrphysik bekommt es erst nach einem Treffer.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/road_network.h"
#include "assets/track_data.h"
#include "core/math.h"
#include "game/lane_path.h"
#include "game/mover_choice.h"
#include "game/road_obstacle.h"
#include "game/route.h"
#include "game/traffic_junctions.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

class Train;

// Ein Fahrzeugtyp, der als Verkehr fahren kann.
struct TrafficKind {
    std::string car;
    float weight = 0;
    std::vector<uint8_t> paints;  // <AUTO>_SKINn
};

// Bezirk der Strecke für die Gewichtsspalte (0x57d000): ab 1000 Spalte 0, sonst id/10 - 1.
int traffic_district(int track_id);
// Verkehrsautos (Nutzung 2, mit Geometrie, Lacken und Gewicht in diesem Bezirk).
std::vector<TrafficKind> traffic_kinds(const std::vector<CarTypeInfo>& cars, int track_id);

// Verkehrsstufe 0..3 eines Rennens ([0x78a2f0]). event_level: Karriere EventDesc +0x134 bzw. die Rennoption des
// Schnellrennens (kQuickRaceTraffic); drift: Driftrennen haben nie Verkehr (0x4b59b0); forced: Startschalter
// -traffic 0..3, -1 = keiner. Ob die Autos auch fahren, entscheidet RaceSetup::traffic_cars (nfsu.ini).
int race_traffic_level(int event_level, bool drift, int forced);
// Optionsblock +0x18 des Schnellrennens: im Speicherabbild für Rundkurs, Sprint, Knockout, Drag und Turnier 1.
constexpr int kQuickRaceTraffic = 1;

// Ein Rennauto, wie es der Verkehr sieht. [0] ist der Spieler.
struct TrafficRacer {
    Vec3 position;
    Vec3 velocity;
    float route_distance = 0;  // in Rennrichtung
    float half_length = 2.3f;
    float half_width = 1.0f;
    bool wrong_way = false;
};

enum class TrafficState : uint8_t {
    Parked,   // unsichtbar und ohne Kollision, wartet auf einen neuen Platz
    Driving,  // kinematisch auf der Spur
    Hit,      // nach einem Treffer mit Fahrphysik
};

struct TrafficCar {
    int kind = 0;   // Index in Traffic::kinds()
    int paint = 1;  // Lack-id
    TrafficState state = TrafficState::Parked;
    int spawn_point = -1;        // >= 0: Auto eines Spawnpunkts (KI-Ziel 5)
    bool past_end_node = false;  // car of a side street behind the end node: may get a new place, drives on until then
    LanePath path;
    float speed = 0;
    float target = 0;       // Zieltempo des letzten Denkschritts
    float brake_rate = 0;   // Verzögerung dazu
    float wheel_angle = 0;  // Drehwinkel der Räder für die Darstellung
    float still_for = 0;    // Hit: Sekunden im Stand
    float route_distance = 0;
    std::unique_ptr<Vehicle> vehicle;
    MoverChoice mover;   // Hit: which physics it drives with
    RouteCursor cursor;  // Projektion auf die Route für die Gegner

    // From now on it drives with its physics.
    void struck();
    // Speed dt seconds on: towards the target speed at the car's own rates.
    float speed_after(float dt) const;
};

struct TrafficSetup {
    int level = 0;  // 0..3
    bool reverse = false;
    uint32_t seed = 1;
    float start_distance = 0;  // Strecke des Startplatzes in Rennrichtung (Sperrzone)
    // The original places traffic by one set of rules in drag races and by another one in all other races (0x421a50).
    // false: the drag rules. true: the street rules.
    bool street_rules = false;
    Mover hit_mover = Mover::Mellow;  // physics of a car that was hit; drag races use the full one (0x425150)
};

enum class HitBy : uint8_t { Player, Opponent };

class Traffic {
public:
    // route und collision müssen das Objekt überleben. grid: die Rennautos am Start.
    Traffic(RoadNetwork network, const std::vector<TrackZone>& zones, const TrackInfo& info, const Route& route,
            const TrackCollision& collision, std::vector<TrafficKind> kinds, const std::vector<CarInfo>& car_infos,
            const TrafficSetup& setup, const std::vector<TrafficRacer>& grid);
    Traffic(const Traffic&) = delete;
    Traffic& operator=(const Traffic&) = delete;

    // Ein Schritt. Vor dem Start (running = false) steht der Verkehr (PhysicsMover 0x477e09 hält jedes Auto).
    void step(float dt, const std::vector<TrafficRacer>& racers, bool running);
    // Rennauto gegen den Verkehr (Vehicle::collide). Getroffene Autos fahren danach mit Fahrphysik. impulse: größter
    // Stoßbetrag.
    bool collide(Vehicle& racer, HitBy by, float* impulse = nullptr);
    // The cars against the train. They do not see it: no entry in their list of neighbours (0x57a910), and nobody asks
    // the closed link for them (docs/module-train.md, "Traffic cars"). Largest impulse, 0 without contact.
    float collide(const Train& train);
    // Eigene Regel: Wird ein Rennauto zurückgesetzt, verschwinden Verkehrsautos um die Stelle.
    void clear_around(Vec3 p, float radius);
    // Hindernisse für die Gegner, out wird ersetzt.
    void obstacles(std::vector<RoadObstacle>& out);
    // The same cars with their next seconds: a driving car stays on its lane, a hit one stays where it is. After
    // obstacles(). out is replaced. traffic_forecast.cpp.
    void forecast(std::vector<ObstacleForecast>& out) const;

    size_t size() const { return cars_.size(); }
    const TrafficCar& car(size_t i) const { return cars_.at(i); }
    bool visible(size_t i) const { return cars_.at(i).state != TrafficState::Parked; }
    // Weltmatrix zum Zeichnen: kinematisch mit der Neigung der Straße, sonst aus der Fahrphysik.
    Mat4 world_matrix(size_t i) const;
    const std::vector<TrafficKind>& kinds() const { return kinds_; }
    const RoadNetwork& network() const { return network_; }
    int race_side() const { return reverse_ ? 1 : 0; }
    int teleports() const { return teleports_; }
    int hits() const { return hits_; }

    // Für Tests: ein Auto an eine Stelle setzen.
    void put(size_t i, int section_id, int node, int side, int lane, float speed);

private:
    struct Candidate {  // Knoten, auf den die Route ein Auto setzen darf
        float distance;
        int section, node;
    };
    struct Blocker {
        Vec3 position;
        Vec3 velocity;
        float half_length, half_width;
        bool racer;
        int index;  // Verkehrsauto, -1 = Rennauto
    };
    struct Ahead {
        float gap = 0;
        float speed = 0;  // entlang der eigenen Fahrtrichtung
        float side = 0;   // quer, positiv = rechts
        bool found = false;
    };

    float race_distance(const LanePath& path) const;
    float section_distance(const RoadSection& s) const;
    float side_street_end(const TrafficCar& car) const;  // m along the route, only of a car of a spawn point
    float ahead_of(float d) const;                       // d in [0, L) auf Rundkursen, sonst unverändert
    int pick_lane(const RoadSection& s, int side, int player_lane);
    struct RoadSpot {  // indices into network_.sections and its nodes, section -1 = none
        int section = -1;
        int node = 0;
    };
    RoadSpot nearest_node(Vec3 p) const;
    int lane_of(Vec3 p) const;
    int player_lane(const TrafficRacer& player) const;
    bool near_traffic(float distance, float spacing, int self) const;
    bool behind_racer(float distance, float spacing, const std::vector<TrafficRacer>& racers) const;
    void choose_kind(TrafficCar& car);
    void place(TrafficCar& car, const LanePath& path, float speed, int spawn_point);
    void park(TrafficCar& car);
    void pose(TrafficCar& car);
    bool start_on_route(TrafficCar& car, size_t i, const std::vector<TrafficRacer>& grid);
    bool start_on_spawn_point(TrafficCar& car, const std::vector<TrafficRacer>& grid);
    // Street rules, traffic_street.cpp.
    bool start_in_side_street(TrafficCar& car, const std::vector<TrafficRacer>& grid);
    bool start_anywhere(TrafficCar& car, const std::vector<TrafficRacer>& grid);
    bool move_along_road(size_t i, const std::vector<TrafficRacer>& racers, float spacing);
    RoadSpot random_road_node(int side);
    bool free_at_start(float distance, const std::vector<TrafficRacer>& grid) const;
    bool free_in_race(float distance, float spacing, size_t self, const std::vector<TrafficRacer>& racers) const;
    int pick_either_side(const RoadSection& s, int& side);
    bool search_forward(const TrafficRacer& player);
    bool place_anew(size_t i, RoadSpot spot, int side, int lane);
    float node_distance(const RoadNode& node) const;
    void teleport(const std::vector<TrafficRacer>& racers);
    bool needs_move(const TrafficCar& car, const TrafficRacer& player) const;
    bool move_to_spawn_point(size_t i, const TrafficRacer& player);
    bool move_to_route(size_t i, const std::vector<TrafficRacer>& racers, float spacing);
    float zone_spacing(const TrafficRacer& player);
    void blockers(size_t self, const std::vector<TrafficRacer>& racers, std::vector<Blocker>& out) const;
    Ahead look(const LanePath& path, float half_length, float half_width, float range,
               const std::vector<Blocker>& list) const;
    void think(size_t i, const std::vector<TrafficRacer>& racers);
    bool pass_obstacle(TrafficCar& car, const Ahead& found, float range);
    static void brake_for(TrafficCar& car, const Ahead& found);
    void yield_at(TrafficCar& car, const JunctionApproach& ahead);
    void drive(size_t i, float dt);
    bool behind_end_node(const TrafficCar& car) const;
    void roll(TrafficCar& car, float dt);

    RoadNetwork network_;
    std::vector<TrackZone> zones_;  // Dichtezonen
    TrackInfo info_;
    const Route& route_;
    const TrackCollision& collision_;
    std::vector<TrafficKind> kinds_;
    int level_ = 0;
    bool reverse_ = false;
    bool street_rules_ = false;
    Mover hit_mover_ = Mover::Mellow;
    float start_distance_ = 0;
    TrafficRandom random_;
    std::vector<TrafficCar> cars_;
    std::vector<Candidate> spots_[2];  // je Seite nach Strecke sortiert
    TrafficJunctions junctions_;
    std::vector<Blocker> blockers_;
    std::vector<SphereContact> contacts_;
    float teleport_timer_ = 0;
    size_t teleport_next_ = 0;
    size_t think_next_ = 0;
    bool think_step_ = false;
    int teleports_ = 0;
    int hits_ = 0;
    int wall_contacts_ = 0;
};

}  // namespace nfsu
