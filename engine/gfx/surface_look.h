#pragma once
#include <cstdint>

#include "core/math.h"

namespace nfsu {

// Shaderkonstanten eines Materials für car.efx, berechnet wie Speed.exe 0x40fae0 (CarMaterial_SetEffectConstants)
// aus dem Material-Record (GLOBALB 0x135200):
//   DiffuseMin  = rgb(+0x34) * (+0x30), w = +0x50          DiffuseRange  = rgb(+0x44) * (+0x40) - Min, w = +0x54 -
//   +0x50 SpecularMin = rgb(+0x60) * (+0x5c), w = 0              SpecularRange = rgb(+0x70) * (+0x6c) - Min, w = 0
//   EnvmapMin   = rgb(+0x84) * (+0x80) * 0.5, w = 0        EnvmapRange   = rgb(+0x94) * (+0x90) * 0.5 - Min, w = 0
//   SpecularPower = [0x7070d4] (1.1) * (+0x58)             EnvmapPower = +0x7c
// Ohne D3D-Typen, damit der Zusammenbau eines Autos ohne Gerät testbar bleibt.
struct CarMaterialConstants {
    float diffuse_min[4] = {1, 1, 1, 1};
    float diffuse_range[4] = {0, 0, 0, 0};
    float specular_min[4] = {0, 0, 0, 0};
    float specular_range[4] = {0, 0, 0, 0};
    float envmap_min[4] = {0, 0, 0, 0};
    float envmap_range[4] = {0, 0, 0, 0};
    float specular_power = 0;
    float envmap_power = 0;
};

// Netzflags (Solid-Kopf +0xc), die 0x40fae0 prüft.
namespace mesh_flag {
constexpr uint32_t CarEffect = 0x80;    // Mesh_FixupGroups 0x40c890: car.efx; fehlt es, nullt 0x40fae0 Diffus und Glanz
constexpr uint32_t Reflective = 0x100;  // fehlt es, nullt 0x40fae0 die Envmap-Terme
}  // namespace mesh_flag

// Regel von 0x40fae0 nach dem Einlesen: Envmap null, wenn Flag 0x100 fehlt oder keine Cubemap da ist
// ([0x700e74] = 0, Grafikstufe 0); sonst Diffus und Glanz null, wenn Flag 0x80 fehlt.
inline CarMaterialConstants gate_car_material(CarMaterialConstants c, uint32_t mesh_flags, bool reflections) {
    if (!(mesh_flags & mesh_flag::Reflective) || !reflections) {
        for (int i = 0; i < 4; ++i) c.envmap_min[i] = c.envmap_range[i] = 0;
    } else if (!(mesh_flags & mesh_flag::CarEffect)) {
        for (int i = 0; i < 4; ++i) c.diffuse_min[i] = c.diffuse_range[i] = c.specular_min[i] = c.specular_range[i] = 0;
    }
    return c;
}

// Aussehen einer Zeichengruppe eines Auto-Solids.
struct SurfaceLook {
    uint32_t texture = 0;           // Texturhash im TextureCache; unbekannt = Gruppe wird nicht gezeichnet
    CarMaterialConstants material;  // ungeklemmte Werte nach 0x40fae0, die Regel oben wendet CarMesh beim Zeichnen an
    uint32_t mesh_flags = 0x4180;   // Netzflags des Solids
    bool translucent = false;       // TPK +0x56 != 0: Alphablending; RenderQueue_BindMaterial 0x40f3d0 setzt dann für
                                    // Autos CULL = 2 (CW) und lässt Tiefenschreiben an
    bool alpha_test = false;        // Texturalpha stanzt aus (TPK +0x55 = 1, vermutet)
};

}  // namespace nfsu
