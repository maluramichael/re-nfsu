#pragma once
// Ein FEng-Paket der Rennanzeige mit den Eingriffen, die der HUD-Code des Spiels pro Bild macht:
// Text, Sprachtext, Textur, Sichtbarkeit (über frontend::PackagePlayer) und dazu Farbe, Drehung um z
// und Größe. PackagePlayer kennt Letztere nicht; das Spiel schreibt sie in den Datenblock des Objekts
// (FEObject::SetColor 0x4f75b0, FEngSetRotationZ 0x4f6a70 -> 0x4ff420, FEImage_SetWidthScaled 0x4f7430,
// FEImage_SetHeightScaled 0x4f74f0). Hier liegen sie als Überschreibung über dem abgespielten Zustand.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/font.h"
#include "frontend/language.h"

namespace nfsu::hud {

// Lage eines Objekts auf dem 640 x 480-Schirm wie frontend::WorldTransform, aber mit Drehung nach
// D3DX-Konvention (Zeilenvektor mal Matrix), passend zu FEngSetRotationZ 0x4f6a70.
using frontend::WorldTransform;

class HudScreen {
public:
    explicit HudScreen(const frontend::FengPackage& package);

    const frontend::FengPackage& package() const { return player_.package(); }
    const frontend::PackagePlayer& player() const { return player_; }
    size_t object_count() const { return player_.object_count(); }

    // FEng::HashName des Namens, -1 wenn nicht da (HudWidget::RegisterString 0x49fdb0 und Co.).
    int find(const char* name) const;
    int find_hash(uint32_t hash) const;

    void update(float dt_ms) { player_.update(dt_ms); }

    // FEObject::SetInvisible 0x4f6910 / SetVisible 0x4f6970. -1 wird ignoriert wie ein Nullzeiger.
    void set_visible(int object, bool visible);
    // HudWidget::SetVisible 0x49fec0 im Fall "zeigen": Gruppen (Typ 5) machen auch ihre Kinder sichtbar.
    void show_widget_object(int object);
    bool visible(int object) const { return object >= 0 && player_.state(object).visible; }

    void set_text(int object, const std::string& text);   // FEObject::SetFormattedText 0x4f68a0
    void set_label(int object, uint32_t label_hash);      // FEString::SetLabelHash 0x4f66f0
    void set_texture(int object, uint32_t texture_hash);  // Bildwechsel (obj+0x24 in HudTach 0x4a03d0)

    void set_color(int object, uint32_t argb);       // FEObject::SetColor 0x4f75b0
    uint32_t color(int object) const;                // GetHudObjectColor 0x49fc90
    void set_rotation_z(int object, float degrees);  // FEngSetRotationZ 0x4f6a70
    void set_shift(int object, float dx, float dy);  // from the place in the package
    void set_size(int object, float sx, float sy);   // Datenblock Size (Bilder in Pixeln, Text als Faktor)
    void set_position_x(int object, float x);        // Datenblock Position (Mitte), 0x4f7000
    // Fonts and texts to measure strings with; they have to outlive the screen. Without them place_after does nothing.
    void measure_with(const std::vector<frontend::Font>* fonts, const frontend::LanguageTable* language) {
        fonts_ = fonts;
        language_ = language;
    }
    // Moves a text so that it begins `gap` pixels behind the end of another one in the same group (0x496010).
    void place_after(int object, int previous, float gap);
    // Drehung um den Drehpunkt (Datenblock Pivot) statt um die Objektmitte, je Objekt eingeschaltet (Drag-Nadel).
    void use_pivot(int object) {
        if (object >= 0) overrides_[object].pivot = true;
    }

    // FEObject::SetScript 0x4f6b70 (Name wird mit FEng::HashName gesucht) und der Test 0x4f6ce0
    // "läuft gerade das Skript mit diesem Namen".
    bool run_script(int object, const char* name);
    bool script_running(int object, const char* name) const;

    // Datenblock nach den Überschreibungen und Lage auf dem Schirm.
    frontend::ObjectData data(int object) const;
    WorldTransform world(int object) const;
    std::optional<float> rotation_override(int object) const { return overrides_[object].rotation; }

private:
    struct Override {
        std::optional<uint32_t> argb;
        std::optional<float> rotation;  // Grad
        std::optional<float> size_x, size_y, x;
        float shift_x = 0, shift_y = 0;
        bool pivot = false;
    };
    frontend::PackagePlayer player_;
    std::vector<Override> overrides_;
    const std::vector<frontend::Font>* fonts_ = nullptr;
    const frontend::LanguageTable* language_ = nullptr;
};

}  // namespace nfsu::hud
