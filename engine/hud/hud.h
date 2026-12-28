#pragma once
// Rennanzeige als fertiges Modul: lädt HUD_SingleRace.fng, Texturen, Schriften, Sprachtexte und die
// Streckenkarte, nimmt pro Bild einen HudState und zeichnet (Hud::RenderPass 0x409cd0: FEng-Paket,
// danach TrackMap::Draw 0x58e810).
//
//   hud::Hud hud(d3d, data_dir, 1001);
//   hud.set_car(max_rpm, redline_rpm);          // einmal je Auto (Zifferblatt, 0x432a30)
//   jedes Bild: hud.update(state, dt); ... Szene ...; hud.draw(w, h);  (zwischen begin_frame und end_frame)
#include <memory>
#include <string>
#include <vector>

#include "frontend/feng_package.h"
#include "frontend/feng_renderer.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "frontend/menu_mouse.h"
#include "frontend/song_chyron.h"
#include "gfx/gfx_device.h"
#include "gfx/texture_cache.h"
#include "gfx/viewport.h"
#include "hud/hud_model.h"
#include "hud/hud_renderer.h"
#include "hud/track_map.h"

namespace nfsu::hud {

// The row of the track map for these settings (0x42e4f0). No map with two players in the drag (0x4b55b0).
int choose_map_mode(const HudSettings& settings);

class Hud {
public:
    Hud(GfxDevice* device, const std::string& data_dir, int track_id, const HudSettings& settings = {},
        const std::string& language = "English");

    void set_car(float max_rpm, float redline_rpm);
    void update(const HudState& state, float dt_seconds);
    void draw(const ScreenRect& screen);

    // Bildschirm über der Anzeige aus INGAMEB.BUN (MU_Pause_PC.fng, PostRaceResults.fng): spielt das Paket ab und
    // zeichnet es nach der Anzeige. "" schließt ihn. Der Aufrufer setzt Texte und Fokus über den Rückgabewert.
    frontend::PackagePlayer* show_screen(const std::string& package);
    frontend::PackagePlayer* screen() { return screen_.get(); }
    // Ein Paket, das der Aufrufer selbst führt (Pausemenü, frontend/pause_menu), mit den Texturen der Anzeige
    // zeichnen. Nach draw().
    void draw_package(const frontend::PackagePlayer& player, const ScreenRect& screen);
    void draw_pointer(const frontend::MenuPointer& pointer, const ScreenRect& screen);
    // Package of INGAMEB.BUN, nullptr if it is not there.
    const frontend::FengPackage* package(const std::string& name) const;
    const std::vector<frontend::Font>& fonts() const { return fonts_; }
    // Neues Lied: Einblendung (frontend/song_chyron.h) über der Anzeige.
    void show_song(const frontend::SongName& song) {
        chyron_.show(frontend::song_text(song, fonts_, frontend::kChyronFields));
    }
    // Anzeigeoptionen im laufenden Rennen übernehmen (Karte, Tacho, Platz, Runden, Rangliste).
    void set_options(const GameOptions& options);

    const HudModel& model() const { return *model_; }
    const TrackMapView* map() const { return map_.get(); }
    const frontend::LanguageTable& language() const { return language_; }

private:
    void build_map();

    [[maybe_unused]] GfxDevice* device_;
    TextureCache textures_;
    std::vector<frontend::Font> fonts_;
    frontend::LanguageTable language_;
    std::vector<frontend::FengPackage> packages_;
    std::unique_ptr<HudModel> model_;
    std::unique_ptr<TrackMapView> map_;
    TrackMapBounds map_bounds_;
    bool has_map_ = false;
    uint32_t map_texture_ = 0;
    HudRenderer renderer_;
    TrackMapRenderer map_renderer_;
    std::unique_ptr<frontend::PackagePlayer> screen_;
    frontend::SongChyron chyron_;
    frontend::FengRenderer screen_renderer_;
    HudState last_;
};

// Lädt die FEng-Pakete von Global/INGAMEB.BUN (dazu GenericDialog.fng aus GLOBALB.BUN) und gibt HUD_SingleRace.fng
// zurück (ohne D3D, für Tests).
std::vector<frontend::FengPackage> load_ingame_packages(const std::string& data_dir);
const frontend::FengPackage& single_race_package(const std::vector<frontend::FengPackage>& packages);

}  // namespace nfsu::hud
