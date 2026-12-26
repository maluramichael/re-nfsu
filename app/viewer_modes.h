#pragma once
// -mode track: Stadt einer Strecke mit freier Kamera, das Spielerauto steht am Start. Welt und Auto wie im Rennen:
//              Spiegelung, Scheinwerfer, Lampen-Flares, car.efx mit Rennlicht und Cubemap aus der Stadt.
// -mode car:   ein Auto zum Ansehen, die Kamera kreist (Pfeile drehen und zoomen). Frontend-Licht (Lichttabelle
//              0x6f3e18, Schatten _SHADOWFE), ohne Cubemap (keine Garage als Welt, entspricht Grafikstufe 0).
#include <memory>
#include <string>

#include "core/math.h"
#include "gfx/car_environment.h"
#include "gfx/texture_cache.h"
#include "mode.h"
#include "scene/car_model.h"
#include "scene/city.h"
#include "scene/free_camera.h"
#include "wall_overlay.h"

namespace nfsu {
class TrackCollision;
}

namespace nfsu::app {

class TrackViewer final : public Mode {
public:
    TrackViewer(Context& ctx, const std::string& track);
    ~TrackViewer() override;
    const char* name() const override { return "track"; }
    void update(float dt) override;
    void draw() override;
    void release_device_resources() override;
    D3DCOLOR clear_color() const override { return City::clear_color(); }

private:
    Context& ctx_;
    TextureCache textures_;
    std::unique_ptr<City> city_;
    std::unique_ptr<CarModel> car_;
    std::unique_ptr<CarEnvironment> environment_;
    Mat4 car_world_ = Mat4::identity();
    FreeCamera camera_;
    std::unique_ptr<WallOverlay> walls_;
    std::unique_ptr<TrackCollision> collision_;
    double clock_ = 0;  // Sekunden seit Start, für Texturanimation (wie race_mode, folgt -fixed-dt)
};

class CarViewer final : public Mode {
public:
    explicit CarViewer(Context& ctx);
    const char* name() const override { return "car"; }
    void update(float dt) override;
    void draw() override;
    D3DCOLOR clear_color() const override { return D3DCOLOR_XRGB(60, 66, 80); }

private:
    Context& ctx_;
    TextureCache textures_;
    std::unique_ptr<CarModel> car_;
    float yaw_ = 0.6f;
    float distance_ = 6.5f;
};

}  // namespace nfsu::app
