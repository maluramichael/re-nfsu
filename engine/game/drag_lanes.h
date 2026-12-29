#pragma once
// Fahrspuren der Dragstrecke aus dem Straßennetz der Strecke (Chunk 0x34121 in TRACKB<id>.lzc), dieselben Daten,
// aus denen das Spiel die Spur sucht (GetNearestTrafficLane 0x456e90). Format: Caliko06 docs/re/traffic.md
// "Chunks", "Section", "Node"; Spurfelder aus 0x456e90, an den sechs Dragstrecken gegen die Startmarker geprüft.
//
//   Sektion: Kopf 0x27c (+0x10 s16 Knotenzahl, +0x270 sechs Spurschalter je Seite), dann Knoten zu 0x88 Byte.
//   Knoten: +0 xyz, +0xc / +0x14 Fahrtrichtung der Seite A / B, +0x52 / +0x5e je sechs s16 Querablagen in 1/256 m,
//   entlang (dy, -dx) der Richtung der Seite.
//
// Eigene Vereinfachung: Statt dem Pfad des Autos durch das Netz zu folgen, werden alle Spurpunkte beider Seiten auf
// die Rennroute projiziert; die Spur ist danach nur noch eine Querablage zur Route.
#include <vector>

#include "assets/chunk.h"
#include "game/route.h"

namespace nfsu {

class DragLanes {
public:
    DragLanes(const ChunkFile& trackb, const Route& route);

    // Querablagen (wie RouteSample::lateral) der Spuren bei dieser Strecke, aufsteigend.
    std::vector<float> at(float distance) const;
    // Die Spur, die lateral am nächsten liegt; ohne Spurdaten an dieser Stelle bleibt lateral.
    float nearest(float distance, float lateral) const;
    // Number of the lane next to lateral among those of one side of the road, 0 to 5 from the middle outwards
    // (GetNearestTrafficLane 0x456e90). -1: no lanes here.
    int number(float distance, float lateral, bool backwards) const;
    size_t point_count() const { return points_.size(); }

private:
    struct Point {
        float distance, lateral;
        int side, number;
    };
    std::vector<Point> points_;  // nach distance sortiert
};

}  // namespace nfsu
