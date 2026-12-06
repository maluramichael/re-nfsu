#pragma once

namespace nfsu::frontend {

// Bildschirme des Menüablaufs. UgMenu/UgMap/UgBriefing: Karriere (MU_UG_UndergroundMenu, MU_UG_MapScreen,
// MU_UG_EventBriefing, siehe career_screens.h).
enum class Screen { MainMenu, ModeSelect, TrackSelect, CarSelect, Tuning, UgMenu, UgMap, UgBriefing };

inline bool is_career_screen(Screen s) { return s == Screen::UgMenu || s == Screen::UgMap || s == Screen::UgBriefing; }

}  // namespace nfsu::frontend
