#pragma once
#include <cstdint>

#include "core/math.h"

namespace nfsu {

// Aussehen einer Zeichengruppe eines Auto-Solids für die feste Pipeline (Ersatz für car.efx).
// Ohne D3D-Typen, damit der Aufbau eines Autos ohne Gerät testbar bleibt.
//   Farbe = Textur * (Umgebungslicht * ambient + Licht * N.L * diffuse) + Glanz + Texturalpha * reflection
// car.efx (Caliko06 car_assets.md Abschnitt 3): out = 2*tex*diffuse + 2*tex.a*(specular + 2*env);
// die Umgebungs-Cubemap fehlt hier, reflection ist ein konstanter Ersatz.
struct SurfaceLook {
    uint32_t texture = 0;   // Texturhash im TextureCache; unbekannt = weiße Ersatztextur
    Vec3 ambient = {1, 1, 1};
    Vec3 diffuse = {1, 1, 1};
    Vec3 specular = {0, 0, 0};
    float specular_power = 8;
    Vec3 reflection = {0, 0, 0};
    float alpha = 1;        // Materialalpha, wirkt nur bei translucent
    bool translucent = false;  // zweiter Durchgang mit Alphablending, ohne Tiefenschreiben
    bool alpha_test = false;   // Texturalpha stanzt aus (1-Bit-Alpha, z. B. Ecken der Rad-Rückwand)
};

}  // namespace nfsu
