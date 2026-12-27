#pragma once
// Was der Spielcode auf der RACE MAP füllt: die Streckenkarte im Hintergrundpaket MU_TrackMapScroller.fng. Ohne das
// stehen dort weiße, gelb getönte Flächen. The row of event icons above it is icon_row.h.
#include <string>

#include "frontend/feng_player.h"

namespace nfsu::frontend {

// Texturname des Kartenbilds einer Strecke (TrackSelect::GetTrackBackgroundString 0x4b92a0). Die Texturen liegen in
// Global/DYNTEX.BIN, die Streckenlinie heißt immer TRACK_<id>_SPLINE (0x4bbd3d).
std::string track_map_background(int track_id);
// Gehört diese Textur zu den Streckenkarten?
bool is_track_map_texture(const std::string& name);
// Symbol eines Events (EventMap::SetModeIcon 0x4c4920), career_mode wie CareerEvent::mode.
std::string mode_icon_name(uint32_t career_mode, bool tournament);

// Vor dem ersten Event: Bild und Linie sind aus (Konstruktor 0x4bb5d0).
void hide_track_map(PackagePlayer& scroller);
// Karte der Strecke zeigen (0x4bba40, 0x4bb8f0, 0x4bb980): Sprints (Modusmaske Bit 2) nehmen SprintImage und
// SprintEffect, alle anderen TrackImage und TrackEffect; die Linie pulsiert.
void show_track_map(PackagePlayer& scroller, int track_id, bool sprint);

}  // namespace nfsu::frontend
