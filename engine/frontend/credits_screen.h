#pragma once
// CREDITS (OPTIONS, Credits.fng, Screen_Credits 0x4d7240) ohne Grafik: die Zeilen CREDITS_LINE_00000..00999 aus der
// Sprachdatei laufen von unten nach oben durch die NameLine-Felder des Pakets. Belegt in
// docs/frontend/karriere-bildschirme.md.
#include <string>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/language.h"

namespace nfsu::frontend {

class CreditsScreen {
public:
    // Paket frisch geladen: Zeilen aus der Sprachdatei sammeln (0x4d6f40) und von vorn beginnen.
    void setup(PackagePlayer& page, const LanguageTable& language);
    void update(float dt_ms, PackagePlayer& page);

    // Alle Zeilen sind einmal oben hinaus.
    bool done() const { return !lines_.empty() && scrolled_ >= total_ + kStart - kTop; }
    size_t line_count() const { return lines_.size(); }
    float seconds_left() const;

    // Aus Speed.exe: erste Zeile bei y = 240, Tempo 30 je Sekunde (0x6b6ae4), oberhalb -250 (0x6ccc84) weg.
    static constexpr float kStart = 240.0f;
    static constexpr float kTop = -250.0f;
    static constexpr float kSpeed = 30.0f;

private:
    struct Line {
        std::u16string text;
        float y = 0;  // Abstand zur ersten Zeile
        bool header = false;
    };
    struct Field {
        int object = -1;
        float x = 0, width = 0, height = 0;
    };
    void show(PackagePlayer& page);

    std::vector<Line> lines_;
    std::vector<Field> fields_;
    float scrolled_ = 0;
    float total_ = 0;
};

}  // namespace nfsu::frontend
