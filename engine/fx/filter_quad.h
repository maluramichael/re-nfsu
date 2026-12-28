#pragma once
// Vollbild-Vierecke der Filterdurchgänge (filter.efx), ohne D3D. Layout wie im Spiel: 0x30 Byte je Ecke
// (Position xyz, Farbe, vier Texturkoordinatenpaare), Dreiecksfächer mit 2 Dreiecken (DrawPrimitiveUP, Typ 6).
// Ecken in der Reihenfolge des Spiels: oben links (-1, 1), oben rechts (1, 1), unten rechts (1, -1),
// unten links (-1, -1), z = 0, Farbe 0xffffffff (0x40d090, 0x40d370, 0x40d6e0).
// Wie im Original ohne Halbpixel-Ausgleich: die Texturkoordinaten laufen 0..1 über die Ecken -1..1.
#include <array>
#include <cstdint>
#include <optional>

#include "render/types.h"

namespace nfsu::fx {

struct FilterVertex {
    float x, y, z;
    uint32_t color;
    float uv[4][2];
};
static_assert(sizeof(FilterVertex) == 0x30, "Eckenlayout wie im Spiel (Schrittweite 0x30)");

using FilterQuad = std::array<FilterVertex, 4>;
using FilterWeights = std::array<float, 16>;  // four taps, each red, green, blue, alpha

struct FilterPass {
    FilterWeights weights{};
    FilterQuad quad{};
    std::optional<render::Viewport> area = std::nullopt;  // the part of the target it fills, empty: all of it
};

// Grundviereck: alle vier Abgriffe mit uv (0,0), (1,0), (1,1), (0,1) (0x40d6e0, 0x40d370 vor den Versätzen).
FilterQuad base_filter_quad();
// The same quad moved by half a pixel of a target of this size. It covers every sample of the target and reads the
// source at the centres of its pixels. The original leaves half a pixel out on the left and at the top.
FilterQuad centred(FilterQuad quad, int target_width, int target_height);

// BlurDownsample4Tap 0x40d370: Abgriff k bekommt den Versatz (dx, dy) aus der Tabelle (in Texeln der Quelle)
// mal 1/Breite bzw. 1/Höhe der Quelltextur (GetLevelDesc).
// Tabelle 0x7024b8: Gewicht, dx, dy je Abgriff = (0.25, -0.5, -0.5), (0.25, 0.5, -0.5), (0.25, -0.5, 0.5),
// (0.25, 0.5, 0.5).
struct DownsampleTap {
    float weight, dx, dy;
};
extern const std::array<DownsampleTap, 4> kDownsampleTaps;
FilterQuad downsample_quad(uint32_t source_width, uint32_t source_height);

// BlurStreakPass4Tap 0x40d090: Abgriff k = 0..3 verschiebt die Ecken um k * v:
//   oben links (-k v0, -k v1), oben rechts (1 - k v2, -k v1), unten rechts (1 - k v2, 1 - k v3),
//   unten links (-k v0, 1 - k v3).
FilterQuad streak_quad(const std::array<float, 4>& v);

}  // namespace nfsu::fx
