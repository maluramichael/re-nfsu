#pragma once
// Pausemenü des Rennens ohne Grafik: die Liste MU_Pause_PC.fng (Screen_MU_Pause_PC 0x4cd660) und dahinter OPTIONS
// (options_screens.h mit set_race). Die App reicht Tasten herein, zeichnet player() und dialog(), spielt die Töne und
// übernimmt die geänderten Einstellungen ins Rennen (docs/frontend/optionen-und-pause.md, Abschnitt Pausemenü).
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/front_end_flow.h"  // UiSound
#include "frontend/options_screens.h"
#include "game/career_run.h"

namespace nfsu {
class RaceSimulation;
}

namespace nfsu::frontend {

enum class PauseAction { None, Resume, Restart, Leave, Quit };

// What the player loses by leaving, it chooses the text of the question before Leave Race (0x4cddb0).
enum class LeaveCost {
    Loss,        // an ordinary race
    Nothing,     // free run
    Tournament,  // of the career
    Series       // several tracks of the quick race
};
LeaveCost leave_cost(const CareerRun& career);

PausedRace paused_race(const RaceSimulation& sim);

// Was sich an den Einstellungen geändert hat und im laufenden Rennen neu gesetzt werden muss. Die Tachoeinheit liest
// die Anzeige jedes Bild selbst.
struct RaceOptionEffects {
    bool volumes = false;
    bool camera = false;
    bool jump_camera = false;
    bool transmission = false;  // Transmission or Shift Assist
    bool stability_control = false;
    bool damage = false;
    bool hud = false;  // Karte, Tacho, Platz, Runden, Rangliste
    bool bindings = false;

    bool any() const {
        return volumes || camera || jump_camera || transmission || stability_control || damage || hud || bindings;
    }
};
RaceOptionEffects changed_options(const GameOptions& before, const GameOptions& after);

class PauseMenu {
public:
    // Die Pakete des Pausemenüs: aus Global/INGAMEB.BUN, die Tastenbelegung aus FrontEnd/FrontB.lzc und das
    // Meldungsfenster aus Global/GLOBALB.BUN. Ihre Texturen und Schriften hat die Rennanzeige schon geladen.
    static std::vector<FengPackage> load_packages(const std::string& data_dir);

    // language und settings gehören dem Aufrufer.
    PauseMenu(std::vector<FengPackage> packages, const LanguageTable& language, Settings& settings,
              const PausedRace& race);

    // Rennen angehalten: Liste mit Fokus auf "Resume Race".
    void open();
    // Das Fenster soll schließen: "QUIT TO WINDOWS ?" öffnen, solange keine Meldung offen ist.
    void request_quit();
    void press(MenuKey key);
    // Mouse, once per frame (as FrontEndFlow::point).
    void point(const MenuPointer& pointer, const std::vector<Font>* fonts);
    // Escape oder die belegte Pausetaste: eine Ebene zurück, auf der Liste geht das Rennen weiter.
    void escape();
    void update(float dt_ms);

    const PackagePlayer& player() const { return *player_; }
    const PackagePlayer* dialog() const { return dialog_.get(); }
    const PackagePlayer* bar() const { return bar_ ? &bar_->player() : nullptr; }
    bool in_options() const { return screen_.has_value(); }
    // Die Pakete der Tastenbelegung dunkeln nichts ab, die Anzeige läge quer darüber.
    bool hides_hud() const { return screen_ == Screen::OptionsControls; }

    // Tastenbelegung (wie FrontEndFlow, für MenuInput).
    bool capturing() const { return screen_ == Screen::OptionsControls && options_.capturing(); }
    const OptionsScreens& options() const { return options_; }
    void set_leave_cost(LeaveCost cost) { leave_cost_ = cost; }
    void set_mirror_row(bool shown) { options_.set_mirror_row(shown); }
    void capture_key(int virtual_key) { options_.capture_key(virtual_key, *player_); }
    void capture_joy(const JoyInput& input) { options_.capture_joy(input, *player_); }

    PauseAction take_action();
    // changes.save: nfsu.ini schreiben.
    OptionsChanges take_changes() { return options_.take_changes(); }
    // Seit dem letzten Aufruf (bzw. seit open) geändert.
    RaceOptionEffects take_effects();
    std::vector<UiSound> take_sounds();

private:
    void show_list(const char* focus);
    void show(Screen screen);
    void open_dialog(uint32_t message);
    void ask_before(PauseAction action);
    void ask_options(const std::u16string& text);
    void press_dialog(MenuKey key);
    void press_bar(BarAction action);
    const FengPackage& require(const char* name) const;

    std::vector<FengPackage> packages_;
    const LanguageTable& language_;
    Settings& settings_;
    OptionsScreens options_;
    std::optional<Screen> screen_;  // nullopt: die Liste
    std::unique_ptr<PackagePlayer> player_;
    std::unique_ptr<PackagePlayer> dialog_;
    PauseAction asked_ = PauseAction::None;  // what OK in the open question does, None: the window only reports
    LeaveCost leave_cost_ = LeaveCost::Loss;
    bool options_question_ = false;  // the open window asks before a renderer change
    std::unique_ptr<MenuBar> bar_;
    GameOptions applied_;
    PauseAction action_ = PauseAction::None;
    std::vector<UiSound> sounds_;
};

}  // namespace nfsu::frontend
