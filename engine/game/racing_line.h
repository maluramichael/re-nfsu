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

// Wandkontakt eines Autos mit zwei Kugeln (vorn, hinten), nur Flag-2-Wände (eigene Regel der Integration, siehe
// race_simulation.h). Gibt den größten Stoß zurück und zählt die Kontakte.
float resolve_wall_contacts(const TrackCollision& collision, Vehicle& car, std::vector<SphereContact>& scratch,
                            int& contacts);

// Prüffahrer für Zeitfahrten (-autodrive): sucht beim ersten Aufruf die ganze Fahrt ab dem Stand des Autos und
// spielt die Eingaben dann je Physikschritt ab. Strahlsuche mit Kopien des Autos, der echten Fahrphysik und den
// Wänden: alle 0,2 s jede behaltene Fahrt mit mehreren Fahrweisen (Versatz zur Linie, Anteil am erlaubten Tempo)
// fortsetzen und die besten behalten. Fahrten in Rücksetzzonen oder im freien Fall scheiden aus. Das Ergebnis zeigt,
// dass es eine Eingabefolge mit dieser Zeit gibt; es sagt nichts darüber, wie leicht ein Mensch sie trifft.
class LineDriver {
public:
    LineDriver(RacingLine line, const TrackCollision& collision, const std::vector<TrackZone>& zones, bool reverse,
               float finish);

    // Eingaben für den nächsten Physikschritt (1/60 s). car muss das Auto sein, das sie ausführt.
    VehicleControls drive(const Vehicle& car);
    const RacingLine& line() const { return line_; }

private:
    void plan(const Vehicle& start);

    RacingLine line_;
    const TrackCollision& collision_;
    std::vector<TrackZone> zones_;  // Rücksetzzonen dieser Richtung
    float finish_;                  // Strecke der Ziellinie auf der Route
    std::vector<VehicleControls> plan_;
    size_t at_ = 0;
};

}  // namespace nfsu
