#pragma once
// -mode menu: Hauptmenü aus den FEng-Paketen (engine/frontend). QUICK RACE, Modus und Strecke wählen,
// Enter auf der Strecke führt in die Autowahl (Auto in 3D mit Frontend-Licht, C = Tuning), Enter dort startet
// das Rennen (ModeRequest "race").
#include <memory>
#include <string>
#include <vector>

#include "frontend/front_end.h"
#include "gfx/border_fill.h"
#include "gfx/texture_cache.h"
#include "scene/car_model.h"
#include "mode.h"

namespace nfsu::app {

class MenuMode final : public Mode {
public:
    explicit MenuMode(Context& ctx);
    const char* name() const override { return "menu"; }
    void update(float dt) override;
    void draw() override;
    void release_device_resources() override { border_.release(); }

private:
    void press_scripted(float dt);
    void update_car(float dt);

    Context& ctx_;
    frontend::FrontEnd menu_;
    std::vector<std::string> keys_;  // aus -keys, nur beim ersten Menü
    size_t next_key_ = 0;
    float key_timer_ = 1.5f;
    // Auto der Autowahl, erst beim ersten Bedarf geladen.
    TextureCache car_textures_;
    std::unique_ptr<CarCatalog> catalog_;
    std::unique_ptr<CarModel> car_;
    std::string car_name_;
    float car_yaw_ = 0.6f;
    BorderFill border_;  // Ränder um das 4:3-Menü
};

}  // namespace nfsu::app
