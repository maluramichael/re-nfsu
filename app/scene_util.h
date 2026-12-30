#pragma once
// Kleine Helfer, die mehrere Modi brauchen.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/math.h"
#include "gfx/device.h"
#include "physics/vehicle.h"
#include "scene/camera_view.h"
#include "scene/car_model.h"
#include "scene/city.h"
#include "scene/world_view.h"

namespace nfsu::app {

// Weltmatrix eines stehenden Autos: Zeilen vorn, links, oben, Position (wie Vehicle::world_matrix).
inline Mat4 pose_matrix(Vec3 position, float heading) {
    const float c = std::cos(heading), s = std::sin(heading);
    Mat4 m = Mat4::identity();
    m.m[0][0] = c;
    m.m[0][1] = s;
    m.m[1][0] = -s;
    m.m[1][1] = c;
    m.m[3][0] = position.x;
    m.m[3][1] = position.y;
    m.m[3][2] = position.z;
    return m;
}

// Blickrichtung aus einer Ansichtsmatrix wie Mat4::look_at (Zeilenvektoren): dritte Spalte der Drehung.
inline Vec3 view_forward(const Mat4& v) {
    return normalize(Vec3{v.m[0][2], v.m[1][2], v.m[2][2]});
}

// Ansicht auf die Stadt aus Auge und Blickziel, Projektion wie BuildProjection 0x40dd00 mit dem Sichtfeld fov
// (65536 = Vollkreis, Vorgabe der Spielansicht 0x32dc).
inline CityView city_view(const Device& device, Vec3 eye, Vec3 target, bool reverse, uint16_t fov = CameraView{}.fov) {
    CityView v;
    v.eye = eye;
    v.forward = normalize(target - eye);
    v.view = Mat4::look_at(eye, target, {0, 0, 1});
    v.projection = game_projection(fov, float(device.width()), float(device.height()), 0.5f, 3000.0f);
    v.viewport_width = float(device.width());
    v.flags = player_view_flags(reverse);
    return v;
}

// One side of the cube map of the car paint, seen from the eye of the player view: only the world and the lamps.
inline CityView cube_side_view(const CityView& player, const Mat4& view, const Mat4& projection, int edge) {
    CityView side = player;
    side.view = view;
    side.projection = projection;
    side.forward = view_forward(view);
    side.viewport_width = float(edge);
    side.cube_side = true;
    side.screen_width = player.viewport_width;
    side.headlight_car = nullptr;
    side.figures = nullptr;
    side.options.road_reflection = 0;
    side.options.headlights = 0;
    return side;
}

// Darstellungspose eines Autos aus der Fahrphysik: Karosserie mit Wanken, Nicken und Einfedern
// (Vehicle::world_matrix), je Rad Lenkwinkel, Drehwinkel und Einfederung. Die Reihenfolge der Räder legt
// car_render fest (vorn links, vorn rechts, hinten rechts, hinten links); zugeordnet wird über die Lage des
// Rads, nicht über den Index. Vorzeichen stimmen überein: Lenkung positiv = links, Drehung positiv = vorwärts,
// Einfederung positiv = Rad näher an der Karosserie.
inline CarPose car_pose_of(const Vehicle& vehicle) {
    CarPose pose;
    pose.body = vehicle.world_matrix();
    for (int i = 0; i < 4; ++i) {
        const WheelState& w = vehicle.wheel(i);
        const size_t slot = w.front ? (w.left ? 0u : 1u) : (w.left ? 3u : 2u);
        pose.wheels[slot] = {w.steer, w.spin_angle, w.compression};
    }
    return pose;
}

// Zufällige Gegner des Schnellrennens aus den Tuner-Autos der Teile-Datenbank: jedes dritte, damit das Feld
// gemischt ist.
inline std::vector<std::string> pick_opponents(const CarCatalog& catalog, const std::string& player, int count) {
    std::vector<std::string> out;
    for (int pass = 0; pass < 2; ++pass)
        for (const CarTypeInfo& c : catalog.cars()) {
            if (int(out.size()) >= count) return out;
            if (c.is_traffic() || c.name == player || std::find(out.begin(), out.end(), c.name) != out.end()) continue;
            if (pass == 0 && c.index % 3 != 1) continue;
            out.push_back(c.name);
        }
    return out;
}

// Stehendes Auto: Räder in Ruhe.
inline CarPose car_pose_at(const Mat4& world) {
    CarPose pose;
    pose.body = world;
    return pose;
}

}  // namespace nfsu::app
