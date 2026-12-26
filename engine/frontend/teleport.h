#pragma once
// Teleporter for testers (F10 menu, docs/module-menu.md): every track and career event of the game data, and the
// career a jump runs on. A jump never touches the player's own career, it drives a copy.
#include <string>
#include <vector>

#include "assets/track_data.h"
#include "frontend/track_table.h"
#include "game/career.h"

namespace nfsu {

enum class TeleportKit { Carried, NewGame, Everything };

struct TeleportTrack {
    int id = 0;
    frontend::RaceMode mode = frontend::RaceMode::Circuit;
    std::string label;  // "1001 Circuit: CT1 - Market St."
};

// One entry per track of the track table and single player mode it allows, without tracks whose race file
// (TRACKS\TRACKB<id>.LZC) is not there. A track with none of these modes is driven as a circuit.
std::vector<TeleportTrack> teleport_tracks(const std::vector<frontend::TrackInfo>& table, const std::string& data_dir);
// "12 Sprint: CT1 - Market St." from the first stage of the event.
std::string teleport_event_label(const CareerEvent& event, const std::vector<frontend::TrackInfo>& table);
// Name of the race type as -event and ModeRequest::event take it (free run and multiplayer drive as a circuit).
const char* race_event_name(frontend::RaceMode mode);
// The player's career for Carried, a fresh one with the start car for NewGame (and when there is no car yet),
// Carried with every performance part for Everything.
Career teleport_career(const Career& own, TeleportKit kit, const std::string& start_car, int start_price);

}  // namespace nfsu
