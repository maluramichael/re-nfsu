#pragma once
// Karriere ohne Menü, zum schnellen Iterieren (Prüfschalter):
//   -event-id <n>     Karriererennen n direkt starten (Spielstand aus -career, -difficulty), Ergebnis verbuchen und
//                     speichern, dann Programmende.
//   -autocareer <n>   bis zu n Events nacheinander (game/career.h: next_event), je Event eine Logzeile, am Ende eine
//                     Zusammenfassung. Die Seiten nach dem Rennen laufen allein weiter. Mit -testpilot gelten Drag-,
//                     Drift- und Zeitfahr-Etappen, die der Prüfpilot nicht gewinnen kann, als gewonnen (im Log
//                     markiert).
// Ohne Spielstand beginnt eine neue Karriere über den Überspring-Pfad. Story-Filme laufen hier nicht.
#include <cstdint>

#include "mode.h"

namespace nfsu {
struct CareerEvent;
}

namespace nfsu::app {

// Stand eines Laufs, lebt in CareerStore über die Moduswechsel.
struct DirectRun {
    int driven = 0, won = 0, forced = 0, lost = 0;
    uint32_t last_lost = 0;  // zweimal dasselbe Event verloren: der Lauf hängt
    bool event_forced = false;
};

inline bool career_direct(const Options& opt) {
    return opt.event_id >= 0 || opt.autocareer > 0;
}

// Rennobjekt anlegen und die erste Etappe fahren (Career::StartEvent 0x5a0ce0 und StartRaceFromEvent 0x4b5df0).
ModeRequest begin_career_event(CareerStore& store, uint32_t id, int difficulty);
// Erster Moduswunsch eines Laufs ohne Menü; mode "quit", wenn nichts zu fahren ist. Wirft bei unbekanntem Event.
ModeRequest start_career_direct(Context& ctx);
// Nach einem Event: nächstes Rennen oder mode "quit".
ModeRequest continue_career_direct(Context& ctx, const CareerEvent& event, bool won);

}  // namespace nfsu::app
