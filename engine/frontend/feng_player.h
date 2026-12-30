#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_package.h"
#include "frontend/icon_row.h"

namespace nfsu::frontend {

// Laufzustand eines Objekts: aktueller Datenblock, laufendes Skript, Sichtbarkeit, Text vom Code.
struct ObjectState {
    ObjectData data;
    const Script* script = nullptr;
    float time = 0;         // ms im laufenden Skript
    size_t next_event = 0;  // nächstes noch nicht ausgelöstes Ereignis des Skripts
    bool visible = true;
    bool dimmed = false;    // vom Code abgeblendet (set_inactive)
    bool has_text = false;  // true: text ersetzt Paket- und Sprachtext (FEngPrintf / SetLabelHash im Spiel)
    std::u16string text;
    uint32_t label_hash = 0;    // Sprachtext, 0 = keiner
    uint32_t texture_hash = 0;  // Bild vom Code statt der Paketressource (0 = Ressource), wie FEImage-Texturwechsel
    float fit_width = 0;        // from code: a wider line of text is squeezed to this (font units), 0 = as it is
};

// Nachricht, die ein Objekt per Antwortart 2 an den Bildschirmcode weiterreicht
// (z. B. Accept auf "QuickRace": message 0x0c407210, object_hash 0xde511657; so sieht
// Screen_MU_Main_PC::NotificationMessage 0x4b3240 den gedrückten Knopf).
struct Notification {
    uint32_t message = 0;
    uint32_t object_hash = 0;
};

// Lage eines Objekts auf dem 640 x 480-Schirm (Ursprung Mitte, y nach unten): 2D-Abbildung
// p' = origin + axis_x * p.x + axis_y * p.y für Punkte im Objektraum, dazu Tiefe und Farbe (B, G, R, A).
struct WorldTransform {
    float origin_x = 0, origin_y = 0, depth = 0;
    float axis_x[2] = {1, 0};
    float axis_y[2] = {0, 1};
    float color[4] = {255, 255, 255, 255};
};

// Spielt ein FEng-Paket ab: Init-Skripte beim Start, Skriptspuren über die Zeit, Skriptereignisse,
// Nachrichtenantworten und die Knopfauswahl. Kennt kein D3D (Zeichnen: FengRenderer).
class PackagePlayer {
public:
    explicit PackagePlayer(const FengPackage& package);

    const FengPackage& package() const { return *package_; }
    const ObjectState& state(size_t object) const { return states_[object]; }
    size_t object_count() const { return states_.size(); }

    // Zeit weiterschalten (Millisekunden).
    void update(float dt_ms);

    // FEObject::SetScript: startet ein Skript des Objekts von vorn. false, wenn es das Skript nicht gibt.
    bool run_script(int object, uint32_t script_hash);
    // Nachricht an ein Objekt: wertet dessen 'MsgR'-Antworten aus.
    void send(int object, uint32_t message);

    // Knöpfe (Flag 0x10000000), sichtbar und vom Code nicht gesperrt, in Paketreihenfolge.
    std::vector<int> buttons() const;
    int focus() const { return focus_; }
    // cFEng::SetCurrentButton 0x4f5ed0: Unhighlight an den alten, Highlight an den neuen Knopf.
    void set_focus(int object);
    // Pfeiltaste: nächster Knopf in Richtung (dx, dy) auf dem Schirm. false, wenn sich nichts ändert.
    bool move_focus(int dx, int dy);
    // Auswahltaste: Accept an den aktiven Knopf.
    void accept();

    std::vector<Notification> take_notifications();

    // Eingriffe des Bildschirmcodes (wie FEng_SetObjectVisible, FEString::SetLabelHash, FEngPrintf).
    void set_visible(int object, bool visible);
    void set_enabled(int object, bool enabled);
    // Knopf abschalten und sichtbar abblenden (eigene Darstellung für Knöpfe ohne Ziel).
    void set_inactive(int object);
    void set_label(int object, uint32_t label_hash);
    void set_text(int object, const std::u16string& text);
    void set_texture(int object, uint32_t texture_hash);
    // Keeps a text inside a column of ours: see ObjectState::fit_width.
    void fit_text(int object, float width);
    // Move an object without touching its size or colour (PCHelp places CONTEXTHELP at the pointer).
    void set_position(int object, float x, float y);
    // Farbe vom Code (Farbfelder der Lackwahl); Alpha bleibt. Hält wie place das laufende Skript an.
    void set_color(int object, int red, int green, int blue);
    // Lage, Größe und Alpha vom Code (Listenfelder). Hält das laufende Skript an, sonst schriebe es zurück.
    void place(int object, float x, float y, float width, float height, int alpha);

    // The row of pictures of this page (show_thumbs), runs with the time of the page.
    std::optional<IconRow>& icon_row() { return icon_row_; }

    WorldTransform world(int object) const;

    bool has_handler(int object, uint32_t message) const;

private:
    // An object that stays hidden until a message to all objects fades it in. A highlight before that is only noted:
    // its script would show the object too early and "APPEAR" would overwrite its colour.
    struct FadeIn {
        bool waiting = false;
        bool highlighted = false;
    };

    void find_fade_ins();
    void end_fade_in(int object);
    void highlight(int object, uint32_t message, uint32_t script_hash);
    void apply_tracks(int object);
    void fire_events(int object, float up_to);
    void deliver_broadcasts();

    const FengPackage* package_;
    std::vector<ObjectState> states_;
    std::vector<bool> disabled_;
    std::vector<FadeIn> fade_ins_;
    std::vector<Notification> notifications_;
    std::vector<uint32_t> broadcasts_;  // messages to all objects, wait for the end of update()
    std::optional<IconRow> icon_row_;
    int focus_ = -1;
    int message_depth_ = 0;
};

// Wert einer Spur zur Zeit t (ms): Grundwert plus interpolierte Abweichung (siehe Track).
std::array<uint32_t, 4> evaluate_track(const Track& track, float t);

}  // namespace nfsu::frontend
