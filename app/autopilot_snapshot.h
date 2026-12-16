#pragma once
// -autopilot-from <n>: der Autopilot beginnt mit dem Spielstand vor Event n (Teilstrecke, docs/durchspielen.md).
#include "options.h"

namespace nfsu::app {

// Legt den Schnappschuss "vor Event n" eines früheren Laufs (<profiles>/snapshots/before-<n>.txt, von AutopilotGlue
// abgelegt) als Spielerprofil "Autopilot" an. Ohne -autopilot-from nichts. Vor CareerStore::open aufrufen; wirft,
// wenn es den Schnappschuss nicht gibt.
void restore_snapshot(const Options& options);

}  // namespace nfsu::app
