#pragma once
// One look at the city: what City::draw is asked to draw, and what the last call has drawn.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "core/math.h"
#include "gfx/gfx_device.h"
#include "scene/skinned_figure.h"
#include "scene/world_view.h"

namespace nfsu {

using CastPlacer = std::function<void(const Mat4& world)>;

// A model of the city that is not fixed to a place: the train and the plane.
struct MovingModel {
    uint32_t model = 0;  // hash of the solid, from the blocks of the city
    Mat4 world;
    float reach = 0;  // m from its middle to its corners
};

// Eine Ansicht auf die Stadt.
struct CityView {
    Vec3 eye;
    Vec3 forward;  // normiert, Blickrichtung
    Mat4 view;     // row vectors, as the original hands them to Direct3D
    Mat4 projection;
    float viewport_width = 0;  // Bildpunkte, für die projizierte Größe (Detailstufen) und Flares
    float focal() const { return projection.m[0][0] * viewport_width * 0.5f; }  // 0x40dcb0
    // Side of the cube map of the car paint: lamp flares of mode 1. Their size goes by the width of the screen, not by
    // that of the side (0x40dcb0 reads 0x701034 for every view).
    bool cube_side = false;
    float screen_width = 0;  // px, only read for a cube side
    uint32_t flags = 0x1a;   // Ansichtsflags, Spieleransicht vorwärts (scene/world_view.h)
    float max_distance = 0;  // > 0: zusätzlich nichts zeichnen, dessen Quader weiter weg liegt
    bool sky = true;         // the rear view mirror draws none (0x409580 queues it for the player view only)

    // Grafikoptionen des Spiels, Standard Stufe 3 (alles an).
    WorldRenderOptions options;
    // Sekunden für UV-Verschiebung und Texturanimation, vom Aufrufer aus der Zeitquelle (core/frame_clock.h).
    double time = 0;
    // Weltmatrix des Spielerautos (Zeilen vorn, links, oben, Position wie Vehicle::world_matrix). Ohne Auto
    // kein Scheinwerfer (im Spiel schaltet 0x408410 Ansicht 8 nur im Rennen mit Spieleransicht ein).
    const Mat4* headlight_car = nullptr;
    // Bei road_reflection >= 2 zeichnet das Spiel die Autos auch in die Spiegelung (0x409580: RenderFrame_DrawCars,
    // DrawShowcaseCarList für Ansicht 0x7405e0). Wird aufgerufen, während das Spiegelziel gebunden ist;
    // die Weltmatrix spiegelt man mit reflected_placement_matrix.
    std::function<void(GfxDevice*)> draw_reflected_cars;
    // Set: draws the car lights into the reflection, after its lamp flares (0x409650,
    // RaceEffects::draw_reflected_flares).
    std::function<void()> draw_reflected_flares;
    // Autos der Spieleransicht. RenderFrameMain 0x409580 zeichnet sie nach der Welt und vor den Lampen-Flares;
    // gesetzt ruft draw sie an dieser Stelle. Ohne Rückruf
    // zeichnet der Aufrufer die Autos nach draw, dann liegen sie über den Flares.
    std::function<void(GfxDevice*)> draw_cars;
    // Set: draws the cars that stand in the headlights into the picture of their shadows (enhanced look). Calls place
    // with the world matrix of each part before it draws the part.
    std::function<void(GfxDevice*, const CastPlacer& place)> cast_cars;
    // People with bones, in this view and in its reflection on the road (0x592100). Not into the sides of the cube map.
    const std::vector<SkinnedFigure>* figures = nullptr;
    // Not in the reflection on the road: train and plane have no model for it (+0x5c of the object is 0).
    const std::vector<MovingModel>* moving_models = nullptr;
    // Set: draws the lamp flares of the player view through it (RaceEffects::flare_layer, light streaks 0x409b70).
    std::function<void(const std::function<void()>&)> flare_layer;
};

// Was das letzte draw gezeichnet hat (für Tests und das Protokoll).
struct CityDrawStats {
    int boundary_id = -1;  // Grenzpolygon der Kamera, -1 außerhalb aller
    size_t sections = 0;
    size_t placements = 0;  // gezeichnete Platzierungen
    size_t culled_lod = 0;  // zu klein oder hinter der Kamera (0x445e10)
    size_t culled_frustum = 0;
    size_t culled_mask = 0;  // Ansichtsflags (0x445ec0)
    bool sky = false;
    size_t reflected_placements = 0;    // in der Straßenspiegelung gezeichnet
    size_t figures = 0;                 // people of CityView::figures in the player view
    size_t headlight_placements = 0;    // im Scheinwerferkegel (Flag 0x200)
    size_t groups_by_effect[7] = {};    // gezeichnete Gruppen je Effektplatz (WorldEffect)
    size_t groups_without_texture = 0;  // nicht gezeichnet, Textur unbekannt (0x40c910), wie oben alle Durchgänge
    size_t flares = 0;                  // Flare-Vierecke in der Spieleransicht
    size_t reflected_flares = 0;        // Flare-Vierecke in der Spiegelung
};

}  // namespace nfsu
