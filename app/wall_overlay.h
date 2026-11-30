#pragma once
// -walls: zeichnet die Wände der Streckenkollision (Flag 2) als Linien über die Stadt. Prüfhilfe, ob Kollision und
// Grafik zusammenpassen. Wände mit Flag 4 reichen über die volle Höhe (z -508..508); sie werden auf 3 m über
// dem Boden gekürzt.
#include <d3d9.h>

#include <cstdint>
#include <vector>

#include "core/math.h"

namespace nfsu {
class TrackCollision;
}

namespace nfsu::app {

class WallOverlay {
public:
    explicit WallOverlay(const TrackCollision& collision);
    // Erwartet gesetzte VIEW/PROJECTION; zeichnet Linien im Umkreis radius um center.
    void draw(IDirect3DDevice9* device, Vec3 center, float radius) const;

private:
    struct Vertex {
        float x, y, z;
        uint32_t color;
    };
    std::vector<Vertex> lines_;
};

}  // namespace nfsu::app
