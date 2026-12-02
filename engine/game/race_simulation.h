#pragma once
// Ein Rennen ohne Grafik: Streckendaten, Kollision, Fahrphysik aller Autos, KI-Fahrer und Rennablauf.
// nfsu.exe (app/race_mode) zeichnet es und gibt die Spielereingabe hinein; nfsu_test fährt es headless.
//
// Verbindet die Pakete:
//   assets/track_data (Route, Zonen, Marker), physics/track_collision (GroundSource, Wände),
//   physics/vehicle (PhysicsMover 0x4774a0), game/race (RaceManager), game/ai_driver.
// Eigene Regeln der Integration (nicht aus Speed.exe), im Code markiert: Wandkontakt mit zwei Kugeln je Auto,
// Festhalten im Countdown über die Handbremse, Zurücksetzen festgefahrener KI-Autos, Sichtprüfung der KI.
#include <memory>
#include <string>
#include <vector>

#include "assets/track_data.h"
#include "game/ai_driver.h"
#include "game/race.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

struct RaceSetup {
    int track_id = 1001;
    int laps = 2;
    bool reverse = false;
    std::string player_car = "RX7";
    std::vector<std::string> opponent_cars;  // je Eintrag ein KI-Gegner
    bool autodrive = false;                  // Spielerauto fährt die KI
};

struct SimRacer {
    std::string car;
    std::unique_ptr<Vehicle> vehicle;
    std::unique_ptr<AiDriver> ai;  // Gegner; beim Spieler nur mit autodrive
    float stuck_for = 0;           // Sekunden ohne kStuckDistance Fortschritt (nur KI)
    Vec3 anchor;                   // Ort, an dem diese Zeit begann
    VehicleControls last_controls; // Eingaben des letzten Physikschritts (Bremslicht, Effekte)
};

class RaceSimulation {
public:
    static constexpr float kStep = 1.0f / 60.0f;  // fester Physikschritt (Vehicle teilt intern weiter)
    // Eigene Regel: Steht ein Auto im laufenden Rennen so lange, wird es auf die Route zurückgesetzt.
    static constexpr float kStuckReset = 8.0f;
    static constexpr float kStuckDistance = 10.0f;

    // Lädt Global/GLOBALB.BUN (Streckenliste, CarTypeInfo) und Tracks/TRACKB<id>.lzc. Wirft bei fehlenden Daten.
    RaceSimulation(const std::string& data_dir, const RaceSetup& setup);
    RaceSimulation(const RaceSimulation&) = delete;
    RaceSimulation& operator=(const RaceSimulation&) = delete;

    // Spielereingabe für die nächsten Schritte (ein Schaltwunsch gilt einmal).
    void set_player_controls(const VehicleControls& c);
    // Ein Bild: feste Physikschritte, dann Rennablauf und Ereignisse (Zurücksetzen wird hier ausgeführt).
    void update(float dt);
    // Ereignisse seit dem letzten Aufruf (nach der Ausführung, zum Anzeigen und Protokollieren).
    std::vector<RaceEvent> take_events();
    void request_player_reset();

    const Race& race() const { return *race_; }
    const TrackInfo& track_info() const { return info_; }
    const TrackData& track() const { return track_; }
    const TrackCollision& collision() const { return *collision_; }
    size_t racer_count() const { return racers_.size(); }
    const SimRacer& racer(size_t i) const { return racers_.at(i); }
    VehicleState state_of(size_t i) const;
    int wall_contacts() const { return wall_contacts_; }
    int car_contacts() const { return car_contacts_; }
    // Größter Stoß eines Autos gegen den Spieler (Teilnehmer 0) seit dem letzten Abruf, für die Crashkamera.
    float take_player_impact() {
        const float j = player_impact_;
        player_impact_ = 0;
        return j;
    }

private:
    void physics_step(bool running);
    void resolve_walls(Vehicle& v);
    void handle_events();

    TrackInfo info_;
    TrackData track_;
    std::unique_ptr<TrackCollision> collision_;  // vor den Autos: Vehicle hält eine Referenz
    std::vector<CarInfo> car_infos_;
    std::unique_ptr<Race> race_;                 // vor racers_: AiDriver halten race_->route()
    std::vector<SimRacer> racers_;               // [0] = Spieler
    VehicleControls player_controls_;
    std::vector<SphereContact> contacts_;
    std::vector<RaceEvent> events_;
    float accumulator_ = 0;
    int wall_contacts_ = 0;
    int car_contacts_ = 0;
    float player_impact_ = 0;
};

}  // namespace nfsu
