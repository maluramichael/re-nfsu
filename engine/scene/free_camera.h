#pragma once
#include <cmath>

#include "core/math.h"
#include "platform/window.h"

namespace nfsu {

// Freie Kamera in der Z-oben-Welt des Spiels.
// W/S vor und zurück, A/D seitlich, Q/E runter und hoch, Pfeiltasten drehen, Umschalt schneller.
class FreeCamera {
public:
    Vec3 position;
    float yaw = 0;    // um z, 0 = Blick entlang +x
    float pitch = 0;  // nach oben positiv

    void look_at(Vec3 target) {
        const Vec3 d = target - position;
        yaw = std::atan2(d.y, d.x);
        pitch = std::atan2(d.z, std::sqrt(d.x * d.x + d.y * d.y));
    }

    Vec3 forward() const {
        return {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    }

    void update(const Window& w, float dt) {
        const float turn = 1.6f * dt;
        if (w.key_down(VK_LEFT)) yaw += turn;
        if (w.key_down(VK_RIGHT)) yaw -= turn;
        if (w.key_down(VK_UP)) pitch += turn;
        if (w.key_down(VK_DOWN)) pitch -= turn;
        const float limit = 1.5f;
        pitch = pitch > limit ? limit : (pitch < -limit ? -limit : pitch);

        const float speed = (w.key_down(VK_SHIFT) ? 120.0f : 30.0f) * dt;
        const Vec3 f = forward();
        const Vec3 right = {std::sin(yaw), -std::cos(yaw), 0};
        if (w.key_down('W')) position = position + f * speed;
        if (w.key_down('S')) position = position - f * speed;
        if (w.key_down('D')) position = position + right * speed;
        if (w.key_down('A')) position = position - right * speed;
        if (w.key_down('E')) position.z += speed;
        if (w.key_down('Q')) position.z -= speed;
    }

    Mat4 view() const { return Mat4::look_at(position, position + forward(), {0, 0, 1}); }
};

}  // namespace nfsu
