#pragma once
// Texteingabe der Frontend-Felder ohne Grafik (Profilname). Nach TextEntry_HandleChar 0x411340, dem Ergebnis
// 0x4117b0 und der Anzeige 0x41f240 (Dekompilat bei Caliko06, census/ghidra): Buchstaben und Ziffern werden an der
// Schreibmarke eingefügt, Rücktaste (8) löscht davor, Eingabe (13) und Tab (9) schließen ab, Escape (27) bricht ab.
// Ein leerer Abschluss ist ein Abbruch. Die Schreibmarke blinkt als '|' im Wechsel von 0,2 s (0x6cc960).
// More than letters and digits is only allowed in the online fields: extra names those characters.
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

namespace nfsu::frontend {

class TextEntry {
public:
    enum class Event { None, Changed, Accepted, Cancelled };

    void start(size_t limit, std::string extra = {}) {
        extra_ = std::move(extra);
        text_.clear();
        cursor_ = 0;
        limit_ = limit;
        clock_ = 0;
        active_ = true;
    }
    void stop() { active_ = false; }
    bool active() const { return active_; }
    const std::string& text() const { return text_; }

    Event put(char c) {
        if (!active_) return Event::None;
        if (c == '\r' || c == '\t') {
            active_ = false;
            return text_.empty() ? Event::Cancelled : Event::Accepted;
        }
        if (c == 27) {
            active_ = false;
            text_.clear();
            return Event::Cancelled;
        }
        if (c == '\b') {
            if (cursor_ == 0) return Event::None;
            text_.erase(--cursor_, 1);
            return Event::Changed;
        }
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if ((!letter && extra_.find(c) == std::string::npos) || text_.size() >= limit_) return Event::None;
        text_.insert(cursor_++, 1, c);
        return Event::Changed;
    }

    // Pfeiltasten (0x411720): Schreibmarke zwischen Anfang und Ende.
    void move(int delta) {
        const int at = std::clamp(int(cursor_) + delta, 0, int(text_.size()));
        cursor_ = size_t(at);
    }

    void update(float dt_ms) { clock_ += dt_ms; }

    // Text mit Schreibmarke: am Ende angehängt, mitten im Wort anstelle des Zeichens darunter (so zeigt es 0x41f240).
    std::string shown() const {
        std::string out = text_;
        const char mark = int(clock_ / kBlinkMs) % 2 == 0 ? '|' : ' ';
        if (cursor_ < out.size())
            out[cursor_] = mark;
        else
            out += mark;
        return out;
    }

private:
    static constexpr float kBlinkMs = 200;
    std::string text_, extra_;
    size_t cursor_ = 0;
    size_t limit_ = 0;
    float clock_ = 0;
    bool active_ = false;
};

}  // namespace nfsu::frontend
