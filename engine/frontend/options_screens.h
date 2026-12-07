#pragma once
// OPTIONS auf den Originalpaketen: Rubrikenwahl (MU_OptionsSelector_PC.fng), Einstellungsliste (MU_Options_PC.fng)
// und Tastenbelegung (PC_keyboard_config.fng, PC_joypad_config.fng). Füllt die Pakete aus config/settings, wertet
// die Tasten aus und ändert dabei die Einstellungen; welches Paket läuft, entscheidet FrontEndFlow. Rubriken,
// Zeilen, Texte und Wertfolgen nach Screen_MU_Options_PC und OptionsSelectorScreen (docs/module-frontend.md,
// Abschnitt Optionen).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "config/settings.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/menu_key.h"
#include "frontend/screen.h"

namespace nfsu::frontend {

// Sprachtexte für Funktionen, die es (noch) nicht gibt, und für das Onlinespiel.
constexpr uint32_t kFeatureDisabledText = 0xf3bd7d4e;  // "Sorry, this feature is currently disabled."
constexpr uint32_t kServerDownText = 0xd97a0791;       // "The master server is currently down. Please try again later."

// Rubriken der Liste. Graphics ist der Bildschirm hinter "Configure Graphics Card" mit den Anzeigeeinstellungen
// der Engine (Fenstermodus, Auflösung, Ganzzahl, Ränder).
enum class OptionsCategory { Audio, Camera, Car, Controller, Display, Graphics };

// Was die App nach einer Änderung tun muss.
struct OptionsChanges {
    bool audio = false;    // Lautstärken sofort übernehmen
    bool display = false;  // Fenster und Oberfläche neu einstellen (beim Verlassen der Grafik)
    bool save = false;     // Einstellungen des Menüs in nfsu.ini schreiben (nach jeder Änderung)
};

class OptionsScreens {
public:
    // settings gehört dem Aufrufer; ohne gilt eine eigene Kopie mit den Vorgaben.
    void set_settings(Settings* settings) { external_ = settings; }
    Settings& settings() { return external_ ? *external_ : own_; }
    const Settings& settings() const { return external_ ? *external_ : own_; }

    const char* package(Screen screen) const;
    // Nach dem Laden des Pakets: Texte, Werte und Fokus setzen.
    void setup(Screen screen, PackagePlayer& player, const LanguageTable& language);
    // Taste: Zielbildschirm (auch derselbe, dann wird neu geladen) oder nullopt.
    std::optional<Screen> press(Screen screen, MenuKey key, PackagePlayer& player, const LanguageTable& language);
    // Meldung für GenericOKDialogMedium.fng.
    std::optional<uint32_t> take_dialog();
    OptionsChanges take_changes();
    // Beim Öffnen aus dem Hauptmenü: oben anfangen.
    void reset();

    OptionsCategory category() const { return category_; }
    // Tastenbelegung: wartet auf eine Taste bzw. einen Joystick-Eingang.
    bool capturing() const { return capturing_; }
    bool joypad_tab() const { return joypad_; }
    void capture_key(int virtual_key, PackagePlayer& player);
    void capture_joy(const JoyInput& input, PackagePlayer& player);
    void cancel_capture(PackagePlayer& player);

    int selected_row() const { return row_; }

private:
    enum class Kind { Choice, Volume, Knob, Action };
    struct Row {
        std::u16string label;
        std::u16string value;
        Kind kind = Kind::Choice;
        int level = 0;          // Volume: 0..10 Balken, Knob: 0..255
        bool available = true;  // false: Zeile zeigt den Wert, ändern meldet "disabled"
    };

    std::vector<Row> rows(const LanguageTable& language) const;
    void change(int step);
    void setup_selector(PackagePlayer& player);
    void setup_list(PackagePlayer& player, const LanguageTable& language);
    void show_list(PackagePlayer& player, const LanguageTable& language);
    void focus_row(PackagePlayer& player, int row);
    void setup_controls(PackagePlayer& player);
    void show_controls(PackagePlayer& player);
    std::optional<Screen> press_selector(MenuKey key, PackagePlayer& player);
    std::optional<Screen> press_list(MenuKey key, PackagePlayer& player, const LanguageTable& language);
    std::optional<Screen> press_controls(MenuKey key, PackagePlayer& player);

    Settings own_;
    Settings* external_ = nullptr;
    OptionsCategory category_ = OptionsCategory::Audio;
    int selected_ = 0;  // Eintrag der Rubrikenwahl
    int row_ = 0;       // Zeile der Liste bzw. Aktion der Belegung (-1: Reiter)
    int column_ = 0;    // Belegung: erste oder zweite Taste
    bool joypad_ = false;
    bool capturing_ = false;
    std::optional<uint32_t> dialog_;
    OptionsChanges changes_;
};

}  // namespace nfsu::frontend
