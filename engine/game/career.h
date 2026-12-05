#pragma once
// Karriere ("GO UNDERGROUND"): Status je Event, Freischaltung, Geld, Spielstand. Reine Logik ohne Grafik.
// Regeln nach dem Original, am Dekompilat des Caliko06-Klons (Commit 78f6fc3) gelesen; Einzelheiten in
// docs/module-race.md Abschnitt "Karriere":
//   Career::ArePrerequisitesDone 0x5a0fc0, OpenAvailableEvents 0x5a1100, RefreshOpenEvents 0x5a2270,
//   StartEvent 0x5a0ce0, WinEvent 0x5a0dc0. Prüfstein: die Siegfolge des Orakels (census/career_oracle.json).
//
// Meilenstein 1 (Karte 3367): ohne Prolog und Filme; neue Karriere wie der Überspring-Pfad des Originals
// (Event 0 gilt als gewonnen, festes Startauto). Safety Races (kind 8) öffnen noch nie (IsPlayerStuck fehlt).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/track_data.h"

namespace nfsu {

enum class EventStatus : uint8_t { Locked = 0, Open = 1, Won = 2, Started = 3, Unknown4 = 4, Lost = 5 };

class Career {
public:
    explicit Career(std::vector<CareerEvent> events);

    // Neue Karriere über den Überspring-Pfad: alles zurück, Event 0 gewonnen (sein Preisgeld auf dem Konto),
    // Karriereauto car. Startauto des Originals ist CarTypeInfo-Index 2 (Name offen).
    void new_game(const std::string& car, int difficulty = 1);

    bool prerequisites_done(const CareerEvent& e) const;
    // Karte aufbauen: erst alle "offen" zurück, dann alles mit erfüllten Voraussetzungen öffnen; Liste der offenen
    // ids > 0, aufsteigend, höchstens 12.
    void refresh_open_events();
    const std::vector<uint32_t>& open_events() const { return open_; }

    void start_event(uint32_t id);
    void win_event(uint32_t id, int difficulty);  // Status 2, Bargeld und "verdient" += Preisgeld[Schwierigkeit]
    void quit_event(uint32_t id);                  // verloren oder abgebrochen: Status 5

    EventStatus status(uint32_t id) const { return id < 256 ? EventStatus(status_[id]) : EventStatus::Locked; }
    const CareerEvent* event(uint32_t id) const { return find_career_event(events_, id); }
    const std::vector<CareerEvent>& events() const { return events_; }
    bool active() const { return active_; }
    float cash() const { return cash_; }
    float earned() const { return earned_; }
    const std::string& car() const { return car_; }
    int difficulty() const { return difficulty_; }
    void set_difficulty(int d) { difficulty_ = d < 0 ? 0 : (d > 2 ? 2 : d); }
    bool finished() const { return status(113) == EventStatus::Won; }  // Finale "Legend of the Street"

    // Spielstand als Text mit Version und Prüfsumme. load: false bei falscher Version oder Prüfsumme (Stand bleibt).
    std::string save() const;
    bool load(const std::string& text);

private:
    std::vector<CareerEvent> events_;
    uint8_t status_[256] = {};
    std::vector<uint32_t> open_;
    bool active_ = false;
    float cash_ = 0, earned_ = 0, spent_ = 0;
    std::string car_;
    int difficulty_ = 1;
};

// Karriere-Rennart (+0x08) in die Rennart der Engine (RaceMode wie Quick Race): Circuit 0 -> 0, Drag 1 -> 5,
// Sprint 2 -> 1, Drift 3 -> 6, Time-Trial 4 -> Sprint 1 (Ersatz, allein gegen das Zeitlimit), Knockout 5 -> 2.
// Tabelle Career::StartRaceFromEvent 0x4b5df0 gegen frontend/track_table.h.
int career_mode_to_race_mode(uint32_t career_mode);
// Name der Rennart für -event / ModeRequest::event.
const char* career_mode_event_name(uint32_t career_mode);

}  // namespace nfsu
