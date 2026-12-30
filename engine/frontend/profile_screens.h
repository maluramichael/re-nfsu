#pragma once
// "USER PROFILE" auf dem Originalpaket MU_UG_NewOrLoad_PC2.fng mit der Leiste PC_menubar.fng: neues Profil mit
// Namenseingabe, vorhandene Profile laden und löschen. Füllt die Pakete aus game/profiles.h und wertet die Tasten
// aus; welches Paket läuft und welche Meldungsfenster offen sind, führt FrontEndFlow. Ohne Grafik, belegt in
// docs/frontend/spielerprofile.md Abschnitt "Spielerprofile".
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "frontend/feng_player.h"
#include "frontend/menu_mouse.h"
#include "frontend/text_entry.h"

namespace nfsu {
class Career;
class Profiles;
struct GameOptions;
}  // namespace nfsu

namespace nfsu::frontend {

class ProfileScreens {
public:
    struct Outcome {
        bool chosen = false;   // ein Profil ist geladen: weiter ins Hauptmenü
        uint32_t message = 0;  // Meldung (Sprachtext-Hash) für GenericOKDialog.fng, 0 = keine
    };

    void set_data(Profiles* profiles, Career* career) {
        profiles_ = profiles;
        career_ = career;
    }
    bool enabled() const { return profiles_ && career_; }
    bool has_profile() const;          // ein Profil ist geladen
    std::string current_name() const;  // Name des geladenen Profils, leer ohne

    const GameOptions* options() const;  // of the loaded profile, nullptr without one

    // Paket frisch geladen: Liste füllen, Auswahl auf das erste Profil, ohne Profile auf NEW DRIVER PROFILE.
    // prefer_new: choose NEW DRIVER PROFILE even when profiles exist (Create Profile dialog).
    void setup(PackagePlayer& page, bool prefer_new = false);
    void move(int dy, PackagePlayer& page);
    // Mouse: row under the pointer selected; for a click the key that does the same. Not while typing a name.
    std::optional<MenuKey> point(const MenuMouse& mouse, PackagePlayer& page);
    void cursor(int dx, PackagePlayer& page);
    Outcome accept(PackagePlayer& page);
    Outcome type(char c, PackagePlayer& page);
    void update(float dt_ms, PackagePlayer& page);
    bool typing() const { return entry_.active(); }
    bool contains(const std::string& name) const;
    // Markiertes Profil, leer auf NEW DRIVER PROFILE (dort tut "Delete Profile" nichts, 0x4184ad).
    std::string selected() const;
    Outcome remove(const std::string& name, PackagePlayer& page);

private:
    void show(PackagePlayer& page);
    void select(PackagePlayer& page, bool on_new);
    void show_entry(PackagePlayer& page);
    Outcome finish(PackagePlayer& page);

    Profiles* profiles_ = nullptr;
    Career* career_ = nullptr;
    TextEntry entry_;
    bool on_new_ = true;
    size_t index_ = 0;     // markiertes Profil
    size_t top_ = 0;       // erstes Profil der fünf Zeilen
    int highlighted_ = 0;  // Zeile mit dem Skript "Highlight", 0 = keine
};

}  // namespace nfsu::frontend
