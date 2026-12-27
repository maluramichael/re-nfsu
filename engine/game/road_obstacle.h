#pragma once
// Ein Hindernis auf der Rennroute, wie es die eigenen Gegner (game/ai_driver, game/drag_race) sehen. Eigene
// Schnittstelle: Die Gegner des Originals fahren auf dem Straßennetz und bekommen ihre Nachbarn von dort.

namespace nfsu {

struct RoadObstacle {
    float distance = 0;       // Strecke auf der Route in Rennrichtung
    float lateral = 0;        // quer zur Route entlang lateral_axis
    float speed = 0;          // Tempo entlang der Route, negativ = Gegenverkehr
    float lateral_speed = 0;  // Tempo quer zur Route (Querverkehr, Spurwechsel)
    float half_length = 2.3f;
    float half_width = 1.0f;
    float height = 0;  // z, gegen Brücken und Unterführungen
};

// A racer as the others see it on the race route (AiDriver::set_rivals).
struct RoadRacer {
    float distance = 0;  // along the route in race direction
    float lateral = 0;   // across the route along lateral_axis
    float along = 0;     // speed along the route, m/s
    float speed = 0;     // total speed, m/s
    float half_length = 2.3f;
    float height = 0;
    bool human = false;
};

}  // namespace nfsu
