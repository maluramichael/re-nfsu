#pragma once
// Internes Menü im Spiel (docs/module-menu.md, Playbook Abschnitt 37): Taste F10 (einstellbar, bind_menu), Reiter
// Interface, Graphics, Sound, Game, Controls, Saves, with cheats also Teleporter (teleporter.h). Die Zeilen stehen in
// config/menu_entries; hier nur Tasten, Zeichnen (TextBitmap in eine Textur, wie die Anzeige des Autopiloten) und das
// Übernehmen. Solange es offen ist, steht das Spiel still. Im Hintergrundmodus, im Autopiloten und bei -turbo öffnet es
// nie.
#include "gfx/gfx_device.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mode.h"
#include "re/menu.h"

namespace nfsu {
class VideoSurface;
class Window;
}  // namespace nfsu

namespace nfsu::app {

class Teleporter;

class InternalMenu {
public:
    // ini_path: wohin geänderte Einstellungen geschrieben werden (nicht in automatischen Läufen, dort ist das Menü
    // aus).
    InternalMenu(Context& ctx, std::string ini_path, bool allowed);
    ~InternalMenu();
    InternalMenu(const InternalMenu&) = delete;
    InternalMenu& operator=(const InternalMenu&) = delete;
    InternalMenu(InternalMenu&&) = delete;
    InternalMenu& operator=(InternalMenu&&) = delete;

    // Je Bild vor dem Spiel. true: Menü offen, das Spiel soll nicht weiterlaufen.
    bool frame(float dt);
    bool is_open() const { return menu_.is_open(); }
    // Öffnet es ohne Taste (Prüfläufe).
    void open();
    // A jump of the Teleporter tab that was chosen in this frame.
    std::optional<ModeRequest> take_jump() { return std::exchange(jump_, std::nullopt); }
    // Nach dem Spiel, zwischen begin_frame und end_frame. Zeichnet nur, wenn offen.
    void draw(GfxDevice* device, int screen_w, int screen_h);

private:
    void close();
    void apply(const std::vector<int>& before);
    using Keys = std::array<bool, 256>;
    Keys read_edges(float dt);
    void handle_keys(const Keys& edge);
    void draw_into_bitmap();
    bool menu_key_pressed() const;
    bool closing_key_held() const;
    void act(const std::string& id);
    void log_selection();

    Context& ctx_;
    std::string ini_path_;
    std::unique_ptr<Teleporter> teleporter_;  // with cheats and game data, else nullptr
    std::vector<re::menu::Entry> entries_;    // the rows of menu_: the settings, then the teleporter
    re::menu::Menu menu_;
    std::optional<ModeRequest> jump_;
    std::string logged_;
    std::vector<int> opened_with_;   // Werte beim Öffnen, um nur Geändertes in die ini zu schreiben
    std::array<float, 256> held_{};  // Sekunden, die eine Taste schon gehalten wird (0 = nicht gedrückt)
    std::array<bool, 256> down_{};
    bool escape_closes_ = true;
    bool closing_ = false;  // closed, but a key that closes the menu is still held
    std::string drawn_;     // Zustand, der in der Textur steht
    std::unique_ptr<VideoSurface> surface_;
};

}  // namespace nfsu::app
