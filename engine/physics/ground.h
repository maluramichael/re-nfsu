#pragma once
#include <cstdint>

#include "core/math.h"

namespace nfsu {

// Ergebnis einer Bodenabfrage unter einem Punkt.
struct GroundHit {
    float height = 0;          // z der Oberfläche
    Vec3 normal = {0, 0, 1};   // Flächennormale (Z oben)
    bool is_wall = false;      // Wand statt befahrbarer Fläche
    uint8_t surface = 0;       // Belag (Zeilenbyte +2 des Polygons, 0x440a40), im Rad wheel+0x150
};

// Vertrag zwischen Kollision (Streckendaten) und Fahrphysik: Die Physik fragt nur hierüber,
// die Kollision implementiert es aus TRACKB 0x34130..0x34134 (Caliko06 track.md "Collision query").
class GroundSource {
public:
    virtual ~GroundSource() = default;
    // Höchste befahrbare Fläche unter p (bis etwas über p.z). false, wenn dort nichts ist.
    virtual bool query(const Vec3& p, GroundHit& out) const = 0;
};

// Ebene z = height, für Tests und als Rückfall.
class FlatGround final : public GroundSource {
public:
    explicit FlatGround(float height = 0) : height_(height) {}
    bool query(const Vec3&, GroundHit& out) const override {
        out = GroundHit{height_, {0, 0, 1}, false};
        return true;
    }

private:
    float height_;
};

}  // namespace nfsu
