#pragma once
// Fahrlinie aus den Kollisionsdaten für den Prüffahrer (-autodrive in Zeitfahrten). Eigene Regel, nicht aus
// Speed.exe: die KI dort fährt auf dem Straßennetz 0x34121/22.
//
// Warum: Die Rennroute läuft auf mehreren Sprintstrecken bis rund 50 m neben der Straße und durch Wände (TRACKB1008:
// bis 80 m). Eine gierige Suche um die Route herum bleibt dort in Sackgassen hängen. Seit Karte 3514 fährt auch die
// Renn-KI auf einer solchen Linie (RaceSimulation::build_ai_line, AiDriver::follow_line).
//
// Verfahren: alle 5 m entlang der Route Kandidaten quer dazu (±70 m); ein Kandidat braucht Boden in Anschlusshöhe,
// Abstand zu Wänden und ein wandfreies Stück zum Vorgänger. Günstigster Weg über alle Stationen (dynamische
// Programmierung), dann auf kleine Krümmung glätten, solange Boden und Abstand bleiben. Dazu je Punkt das Tempo aus
// Kurvenradius und Bremsweg.
#include <vector>

#include "core/math.h"
#include "game/route.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

struct LineSettings {
    float max_speed = 90.0f;     // m/s
    float lateral_accel = 9.0f;  // m/s², Kurvengeschwindigkeit
    float brake_decel = 8.0f;    // m/s², Bremsweg
    float clearance = 1.6f;      // m Abstand der Linie zu Wänden (halbe Autobreite plus Rand)
    // Für die Linie der Renn-KI (RaceSimulation, Karten 3514/3522); der Prüffahrer behält die Vorgaben.
    float half_width = 70.0f;   // m Suchbreite je Seite der Route
    float zone_margin = 0.0f;   // m Abstand zu Rücksetzzonen (0: nur der Punkt selbst darf nicht darin liegen)
    bool end_at_start = false;  // Rundkurs: Das Ende (from + Länge) liegt quer dort, wo der Start liegt
    bool free_start = false;    // Station 0 darf jeder freie Kandidat neben dem Startpunkt sein (Aufpreis je Meter)
};

struct LinePoint {
    Vec3 pos;            // auf dem Boden
    float distance = 0;  // Strecke auf der Route (Fahrtrichtung)
    float speed = 0;     // erlaubtes Tempo in m/s
};

struct RacingLine {
    std::vector<LinePoint> points;
    std::vector<float> blocked;  // Streckenangaben, an denen kein befahrbarer Anschluss gefunden wurde
};

// Tempogrenzen dieses Autos: Querbeschleunigung und Bremsverzögerung auf ebener Fläche mit der Fahrphysik gemessen
// (Kreisfahrt und Vollbremsung bei 126 km/h), davon der Anteil share (der Prüffahrer plant mit 80 %, die
// Rechnung der besten möglichen Zeit mit 100 %). max_speed ist die theoretische Höchstgeschwindigkeit.
LineSettings measure_line_settings(const CarInfo& info, float share = 0.8f);

// Tempo je Linienpunkt aus Kurvenradius und Bremsweg neu setzen (build_racing_line tut das schon).
void set_line_speeds(RacingLine& line, const LineSettings& settings);

// Von start (Boden unter dem Auto) bei der Strecke from bis to (Fahrtrichtung, offene Routen mit from < to).
// zones: Rücksetzzonen (Typ 2 und 3) dieser Fahrtrichtung werden gemieden wie Wände.
RacingLine build_racing_line(const Route& route, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                             Vec3 start, float from, float to, const LineSettings& settings);

// Nächster Linienpunkt zu p, gesucht von 3 Punkten vor bis 8 nach from (keine Abkürzung quer). closed: die Linie
// läuft am Ende in ihren Anfang (Rundkurs).
int nearest_line_point(const RacingLine& line, Vec3 p, int from, bool closed = false);
// Eingaben, um der Linie ab Punkt index zu folgen: offset m links daneben, pace Anteil am erlaubten Tempo.
VehicleControls follow_racing_line(const RacingLine& line, const Vehicle& car, int index, float offset, float pace,
                                   bool closed = false);

// Contacts of a car's collision hull with the track, right after its step: the road first (Vehicle::meet_road), then
// the flag 2 walls (docs/module-dynamics/contacts.md "Contact search"). Returns the hardest hit on a wall and counts
// those.
float resolve_track_contacts(const TrackCollision& collision, Vehicle& car, std::vector<SphereContact>& scratch,
                             int& contacts);

// Test driver for time trials (-autodrive): searches the whole drive from where the car stands at the first call and
// then plays the controls, one per physics step. Beam search with copies of the car, the real vehicle dynamics and the
// walls: every 0.2 s it continues each kept drive in several ways (offset from the line, share of the allowed pace) and
// keeps the best. Drives in reset zones or in free fall drop out. After a bump the plan does not know (a street prop)
// it plans again. The result shows that controls with this time exist, not how easily a person finds them.
class LineDriver {
public:
    LineDriver(RacingLine line, const TrackCollision& collision, const std::vector<TrackZone>& zones, bool reverse,
               float finish);

    // Eingaben für den nächsten Physikschritt (1/60 s). car muss das Auto sein, das sie ausführt.
    VehicleControls drive(const Vehicle& car);
    const RacingLine& line() const { return line_; }
    // Things at the road the plan steers around, as far as there is room (street props).
    void avoid(const std::vector<Box3>& obstacles);

private:
    bool touches_obstacle(const Vehicle& car, int index) const;
    // Plans from the line point start_index up to the finish, or only `horizon` metres of it.
    void plan(const Vehicle& start, int start_index, float horizon);

    RacingLine line_;
    const TrackCollision& collision_;
    std::vector<TrackZone> zones_;              // Rücksetzzonen dieser Richtung
    std::vector<std::vector<Box3>> obstacles_;  // by line point, those near it
    float finish_;                              // Strecke der Ziellinie auf der Route
    struct PlannedStep {
        VehicleControls controls;
        Vec3 position;  // of the car before the step
        int index = 0;  // its place on the line
    };
    std::vector<PlannedStep> plan_;
    size_t at_ = 0;
    bool to_finish_ = true;  // the plan ends at the finish
};

}  // namespace nfsu
