#pragma once
// -mode race: Rennen auf einer Strecke. Die Simulation (Kollision, Fahrphysik, Rennablauf, KI) steckt in
// engine/game/race_simulation; hier kommen Darstellung, Eingabe, Kamera und Ton dazu:
//   Welt:      scene/city mit Streckendaten (Sektionswahl, Himmel)
//   Autos:     scene/car_model (Aussehen aus der Teile-Datenbank) an Vehicle::world_matrix
//   Kamera:    scene/chase_camera, Eingabe game/player_input, Ton über GameAudio
// Anzeige (Runde, Platz, Zeit, Tempo) steht bis zum HUD-Modul im Fenstertitel, der Stand alle 5 s im Log.
#include <memory>
#include <string>
#include <vector>

#include "game/player_input.h"
#include "game/race_simulation.h"
#include "gfx/texture_cache.h"
#include "mode.h"
#include "scene/car_model.h"
#include "scene/chase_camera.h"
#include "scene/city.h"
#include "wall_overlay.h"

namespace nfsu::app {

class RaceSession final : public Mode {
public:
    RaceSession(Context& ctx, const std::string& track, bool reverse, bool from_menu);
    ~RaceSession() override;
    const char* name() const override { return "race"; }
    void update(float dt) override;
    void draw() override;
    D3DCOLOR clear_color() const override { return City::clear_color(); }

private:
    void log_events();
    void update_status(float dt);

    Context& ctx_;
    int track_id_ = 0;
    bool reverse_ = false;
    bool from_menu_ = false;

    TextureCache textures_;
    std::unique_ptr<City> city_;
    std::unique_ptr<RaceSimulation> sim_;
    std::vector<std::unique_ptr<CarModel>> models_;  // je Teilnehmer, gleiche Reihenfolge wie sim_
    std::unique_ptr<ChaseCamera> chase_;
    std::unique_ptr<WallOverlay> walls_;
    PlayerInput input_;

    float finished_for_ = 0;
    float title_timer_ = 0;
    float log_timer_ = 0;
    bool back_held_ = true;  // Rücktaste erst nach dem Loslassen werten (kam evtl. aus dem Menü)
};

}  // namespace nfsu::app
