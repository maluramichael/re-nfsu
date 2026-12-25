#pragma once
// Ergebnis eines Kamerabilds und die Projektion des Spiels.
// Vorbild: Kamera-Objekt der Ansicht (view+0x40 Auge, +0xbc nahe Ebene, +0xc0 ferne Ebene, +0xc4 Sichtfeld u16),
// gesetzt von Camera::SetCameraMatrix 0x47d070; Projektion BuildProjection 0x40dd00.
#include <cstdint>

#include "core/math.h"

namespace nfsu {

struct CameraView {
    Vec3 eye;
    Vec3 target;
    Vec3 up{0, 0, 1};
    Mat4 view = Mat4::identity();  // Ansichtsmatrix wie Mat4::look_at, mit Kamerastoß
    uint16_t fov = 0x32dc;         // view+0xc4, 65536 = 360 Grad
    float near_plane = 0.5f;       // view+0xbc: 0x6cc7dc = 0.5, Ansicht 3: 0x6fbf1c = 0.4
    float far_plane = 10000.0f;    // view+0xc0: CameraMover::ctor 0x4834e0 schreibt 10000.0
};

// Halbwinkel der Projektion in 1/65536 nach 0x40de21..0x40de4b (Spieleransichten 1, 2, 4, 5):
//   waagrecht: ftol(fov * 1.1 * 0.5)               (0x6b7c70 = 1.1)
//   senkrecht: ftol(fov * (h / w) * 1.21 * 0.5)     (0x6b7c74 / 0x6b7c6c = 1.1 / 0.909091)
// Das waagrechte Feld hängt nicht vom Seitenverhältnis ab (breitere Bilder schneiden oben und unten ab).
struct ProjectionAngles {
    int half_x = 0;
    int half_y = 0;
};
ProjectionAngles projection_angles(uint16_t fov, float width, float height);

// Linkshändige Projektion wie Mat4::perspective, aber mit den Winkeln von 0x40dd00 (m00 = 1/tan(half_x),
// m11 = 1/tan(half_y), m22 = f/(f-n), m32 = -n f/(f-n)). Das Original setzt m11 negativ, weil sein
// Ansichtsraum y nach unten hat; Mat4::look_at hat y oben, daher hier positiv.
Mat4 game_projection(uint16_t fov, float width, float height, float near_plane, float far_plane);
Mat4 projection_from_angles(const ProjectionAngles& angles, float near_plane, float far_plane);

// Vertikales Sichtfeld in rad für ein Bild der Größe width x height (2 * half_y).
float vertical_fov(uint16_t fov, float width, float height);

}  // namespace nfsu
