#pragma once
// -mode menu: Hauptmenü aus den FEng-Paketen (engine/frontend). QUICK RACE, Modus und Strecke wählen,
// Enter auf der Strecke startet das Rennen (ModeRequest "race").
#include <string>
#include <vector>

#include "frontend/front_end.h"
#include "mode.h"

namespace nfsu::app {

class MenuMode final : public Mode {
public:
    explicit MenuMode(Context& ctx);
    const char* name() const override { return "menu"; }
    void update(float dt) override;
    void draw() override;

private:
    void press_scripted(float dt);

    Context& ctx_;
    frontend::FrontEnd menu_;
    std::vector<std::string> keys_;  // aus -keys, nur beim ersten Menü
    size_t next_key_ = 0;
    float key_timer_ = 1.5f;
};

}  // namespace nfsu::app
