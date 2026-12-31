#pragma once
#include <cstdint>
#include <vector>

#include "assets/track_stream.h"
#include "core/math.h"
#include "re/frustum.h"

namespace nfsu {

// Regeln, nach denen das Spiel entscheidet, was von der Stadt in einer Ansicht gezeichnet wird.
// Ohne D3D, damit die Tests sie gegen echte Daten prüfen können.

// Ansichtsflags (Ansicht +0x84), gesetzt von 0x53e290 für jede Ansicht der Zeichenliste:
// immer 0x10, Spieleransichten (Typ 1 und 2) zusätzlich 0x02, Vorwärtsrennen ([0x78a2fc] TrackDirection
// == 0) 0x08, Rückwärtsrennen (== 1) 0x04. Spiegel-Ansichten mit 0x800 bekommen 0x40, mit 0x1000 0x20.
namespace view_flag {
constexpr uint32_t Backward = 0x04;
constexpr uint32_t Forward = 0x08;
constexpr uint32_t Player = 0x02;
constexpr uint32_t Always = 0x10;
}  // namespace view_flag

uint32_t player_view_flags(bool reverse);

// Platzierungsflags (0x34103 +0x0e): 0x04 nur vorwärts, 0x08 nur rückwärts, 0x02 Spiegelkopie unter
// der Straße (für die Spiegelung), 0x10 ausgeblendet (Smackables, assets.md), 0x200 Geometrie liegt
// schon in Weltkoordinaten (0x445ec0 legt dann keine Matrix an; alle Straßenstücke TRS*).
namespace placement_flag {
constexpr uint16_t WorldSpace = 0x200;
}

// Section__DrawPlacement 0x445ec0: gezeichnet wird nur, wenn (u8)(Ansicht & (Platzierung ^ 0x60)) == 0.
bool placement_visible(uint32_t view_flags, uint16_t placement_flags);

// Projizierte Größe einer Platzierung (0x445e10), Ergebnis wie dort ganzzahlig abgeschnitten:
//   r = Slotradius (0x34102 +0x44) + 4.0 (0x6b780c), v = Position - Auge
//   v hinter der Kamera (dot(v, Blickrichtung) < -r): 0
//   d = |v| - r;  d <= r: F,  sonst F * r / d
// F ist die Brennweite in Bildpunkten: halbe Bildbreite / tan(halber Öffnungswinkel) (0x40dcb0,
// Ansicht +0xc0), mit D3D-Projektion also proj._11 * Bildbreite / 2.
int projected_size(Vec3 eye, Vec3 forward, Vec3 position, float slot_radius, float focal_pixels);

// Wahl der Detailstufe für normale Ansichten (0x445ec0): unter 2 Bildpunkten nichts, sonst die erste
// Stufe i in 0..3, deren Schwelle <= Größe ist und deren Solid vorhanden ist. -1 = nicht zeichnen.
int choose_lod(const int16_t min_size[6], const bool present[6], int size);

// Welche Sektionen eine Ansicht zeichnet (StreamBoundaries__BuildDrawList 0x446400):
// liegt die Kamera in einem Grenzpolygon, alle geladenen Sektionen 2600..2699 und die geladenen
// Sektionen der Sichtliste dieses Polygons; außerhalb aller Polygone die geladenen mit id % 100 < 10.
// loaded(id) sagt, ob die Sektion gerade geladen ist. boundary_index: Index in stream.boundaries oder -1.
template <typename Loaded>
std::vector<int16_t> select_sections(const TrackStream& stream, int boundary_index, const std::vector<int16_t>& all_ids,
                                     Loaded loaded) {
    constexpr size_t kMax = 0x80;  // Puffer in StreamSections__DrawVisible 0x4465b0
    std::vector<int16_t> out;
    if (boundary_index < 0) {
        for (int16_t id : all_ids)
            if (id % 100 < 10 && loaded(id) && out.size() < kMax) out.push_back(id);
        return out;
    }
    for (int id = 2600; id < 2700; ++id)
        if (loaded(int16_t(id)) && out.size() < kMax) out.push_back(int16_t(id));
    for (int16_t id : stream.boundaries[size_t(boundary_index)].sections)
        if (id >= 0 && loaded(id) && out.size() < kMax) out.push_back(id);
    return out;
}

// Gewünschte (zu ladende) Sektionen (StreamSections::BuildWantedSet 0x444b50): die vier festen
// {2500, 2400, 2600, 2499}, die Immer-Liste der Strecke (0x34154) und die Sichtliste des Polygons,
// in dem der Betrachter steht. preload: in der ersten Runde zusätzlich alle Zeilen mit +0x0a.
std::vector<int16_t> wanted_sections(const TrackStream& stream, int boundary_index, bool first_round);

// Blickmatrix für die Spielwelt. Die Welt ist rechtshändig mit z oben (Kollision x/y eben, z Höhe;
// FreeCamera::right = (sin, -cos, 0)), D3D-Ansichtsraum ist linkshändig. D3DXMatrixLookAtLH legt x = up x vorn
// und spiegelt das Bild deshalb links/rechts (Beleg: SGN_SPEEDLIMIT45 erscheint spiegelverkehrt).
// Hier zeigt x = vorn x up nach rechts, y = x x vorn nach oben; die Matrix hat Determinante -1, die
// Dreieckswicklung kehrt sich um, was ohne Rückseiten-Culling (world*.efx CullMode NONE) keine Rolle spielt.
Mat4 world_view_matrix(Vec3 eye, Vec3 target);

// Sichtpyramide aus Ansicht * Projektion (D3D-Zeilenvektoren), Test gegen achsenparallele Quader.
class Frustum {
public:
    explicit Frustum(const Mat4& view_projection);
    bool intersects(Vec3 box_min, Vec3 box_max) const;

private:
    re::Frustum planes_;
};

}  // namespace nfsu
