#pragma once
// Eigene Regel (nicht aus Speed.exe, dort fährt eine Aktions-KI auf dem Straßennetz): Die Hindernisse der Dragstrecke
// stehen fest, also wird beim Laden einmal ausgerechnet, wie man an ihnen vorbeikommt. Gitter aus Strecke und
// Querablage; ein Schritt darf nur wenig quer ziehen und keine Wand schneiden. Rückwärts vom Ziel her bekommt jede
// Zelle ihre Kosten (Querweg, Abstand zur Spur) und den besten Nachfolger.
#include <cstdint>
#include <vector>

#include "game/drag_lanes.h"
#include "game/route.h"
#include "physics/track_collision.h"

namespace nfsu {

class DragPath {
public:
    // Von der Strecke from bis to (Meter auf der Route).
    DragPath(const Route& route, const TrackCollision& walls, const DragLanes& lanes, float from, float to);

    // Querablage, die man ahead Meter weiter ansteuern soll, wenn man bei (distance, lateral) fährt.
    float aim(float distance, float lateral, float ahead) const;
    // Führt von hier ein Weg ohne Wand bis zum Ende?
    bool open(float distance, float lateral) const;

private:
    static constexpr float kStep = 12.0f;      // m längs
    static constexpr float kCell = 0.5f;       // m quer
    static constexpr float kHalf = 15.0f;      // Gitter von -15 bis +15 m
    static constexpr int kCells = 61;
    static constexpr int kReach = 2;           // Zellen quer je Schritt (1 m auf 12 m)

    int column(float distance) const;
    static int cell(float lateral);

    float from_ = 0;
    int steps_ = 0;
    std::vector<float> cost_;    // Spalte * kCells + Zelle, unendlich = kein Weg
    std::vector<int8_t> next_;   // Querschritt zum besten Nachfolger
};

}  // namespace nfsu
