#include "frontend/career_map.h"

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
std::string track_map_background(int track_id) {
    // Sprints und Drift haben keine eigenen Bilder, sondern zwei gemeinsame Stadtpläne.
    if (track_id >= 1100 && track_id < 1200) {
        const bool second = (track_id >= 1101 && track_id <= 1102) || (track_id >= 1106 && track_id <= 1109);
        return second ? "SPRINT_TRACKS_BACK2" : "SPRINT_TRACKS_BACK";
    }
    if (track_id >= 1300) return track_id < 1305 ? "DRIFT_TRACKS_BACK" : "DRIFT_TRACKS_BACK2";
    return "TRACK_" + std::to_string(track_id);
}

bool is_track_map_texture(const std::string& name) {
    for (const char* prefix : {"TRACK_", "SPRINT_TRACKS_BACK", "DRIFT_TRACKS_BACK"})
        if (name.rfind(prefix, 0) == 0) return true;
    return false;
}

std::string mode_icon_name(uint32_t career_mode, bool tournament) {
    static const char* const kModes[] = {"CIRCUIT", "DRAG", "SPRINT", "DRIFT", "TIME_TRIAL", "LAP_KNOCKOUT"};
    const std::string mode = career_mode < 6 ? kModes[career_mode] : "";
    return "MODE_ICON_" + mode + (tournament ? "_TOURNAMENT" : "");
}

void hide_track_map(PackagePlayer& scroller) {
    for (const char* name : {"TrackImage", "TrackEffect", "SprintImage", "SprintEffect"})
        show_named(scroller, name, false);
}

void show_track_map(PackagePlayer& scroller, int track_id, bool sprint) {
    const uint32_t image = feng_hash(track_map_background(track_id));
    const uint32_t line = feng_hash("TRACK_" + std::to_string(track_id) + "_SPLINE");
    hide_track_map(scroller);
    const int back = find_named(scroller, sprint ? "SprintImage" : "TrackImage");
    const int effect = find_named(scroller, sprint ? "SprintEffect" : "TrackEffect");
    scroller.set_texture(back, image);
    scroller.set_texture(effect, line);
    scroller.set_visible(back, true);
    scroller.set_visible(effect, true);
    scroller.run_script(effect, feng_hash("Pulse"));
}

}  // namespace nfsu::frontend
