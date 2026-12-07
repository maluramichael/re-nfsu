#pragma once
// Karriererennen ohne Menü, zum schnellen Iterieren (Prüfschalter):
//   -event-id <n>   Karriererennen n direkt starten (Spielstand aus -career, -difficulty), Ergebnis verbuchen und
//                   speichern, dann Programmende. Mit -autodrive laufen die Seiten nach dem Rennen allein weiter.
// Ohne Spielstand beginnt eine neue Karriere über den Überspring-Pfad. Story-Filme laufen hier nicht.
// Das ganze Spiel spielt der Autopilot (-autopilot) über die Menüs, nicht dieser Schalter.
#include <cstdint>

#include "mode.h"

namespace nfsu::app {

inline bool career_direct(const Options& opt) {
    return opt.event_id >= 0;
}

// Rennobjekt anlegen und die erste Etappe fahren (Career::StartEvent 0x5a0ce0 und StartRaceFromEvent 0x4b5df0).
ModeRequest begin_career_event(CareerStore& store, uint32_t id, int difficulty);
// Moduswunsch eines Laufs ohne Menü. Wirft bei unbekanntem Event.
ModeRequest start_career_direct(Context& ctx);

}  // namespace nfsu::app
