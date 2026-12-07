#pragma once
// Was ein Routenfahrer (AiDriver) aus den Streckendaten braucht: die fahrbare Linie, die Boden-, Sicht- und
// Straßenprobe. Eigene Regeln (nicht aus Speed.exe), genutzt von der Renn-KI (game/race_simulation) und vom
// Autopiloten (autopilot/race_pilot). Die Prober halten einen Zeiger auf collision, es muss sie überleben.
#include <functional>
#include <vector>

#include "assets/track_data.h"
#include "game/ai_driver.h"
#include "game/racing_line.h"
#include "physics/track_collision.h"

namespace nfsu {

// Eine fahrbare Linie ab start (Strecke from auf der Route) einmal ganz herum bzw. bis zum Ende der Route
// (Karten 3514, 3522). Kostet je nach Länge 0,4 bis 3 s.
RacingLine build_ai_corridor(const Route& route, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                             Vec3 start, float from);

// Boden nahe der Höhe near_z (2 m darüber bis 3,5 m darunter) mit 1,6 m Abstand zu Wänden (AiDriver::follow_line).
AiDriver::GroundAt ai_ground_probe(const TrackCollision& collision);
// Freie Sicht auf Autobreite (AiDriver::set_visibility).
AiDriver::Visibility ai_wall_sight(const TrackCollision& collision);
// Straße ohne Wand an p, p.z = Höhe des Autos (AiDriver::set_obstacles).
std::function<bool(Vec3)> ai_road_probe(const TrackCollision& collision);

}  // namespace nfsu
