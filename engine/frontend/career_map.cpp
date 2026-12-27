#include "frontend/career_map.h"

#include <algorithm>
#include <cmath>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {
// Abstand von der Mitte, bis zu dem ein Eintrag zu sehen ist (0x6ccd18, 0x6ccb70), und bei dem er auf null
// geschrumpft wäre (0x6cc910, 0x6cc914 = 1/320).
constexpr float kThumbWindow = 200.0f;
constexpr float kThumbVanish = 320.0f;
}  // namespace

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

void show_event_thumbs(PackagePlayer& map, const std::vector<std::string>& icons, size_t selected,
                       const ThumbNames& names) {
    std::vector<uint32_t> textures;
    textures.reserve(icons.size());
    for (const std::string& icon : icons) textures.push_back(feng_hash(icon));
    show_thumbs(map, names, textures, selected);
}

void show_thumbs(PackagePlayer& page, const ThumbNames& names, const std::vector<uint32_t>& textures, size_t selected) {
    const int master = find_named(page, names.master);
    if (master < 0) return;
    page.set_visible(master, false);
    const ObjectData m = page.state(size_t(master)).data;
    const float width = m.f(data_offset::Size), height = m.f(data_offset::Size + 1);
    const float center_x = m.f(data_offset::Position), center_y = m.f(data_offset::Position + 1);
    const uint32_t thumb = feng_hash(names.item);
    size_t item = 0;
    for (size_t i = 0; i < page.object_count(); ++i) {
        if (page.package().objects[i].hash != thumb) continue;
        if (item >= textures.size()) {
            page.set_visible(int(i), false);
            continue;
        }
        // 0x4f8b80: Mitte im Abstand der Breite, Größe 1 - |x| / 320, Unterkante bleibt, Alpha mit der dritten Potenz.
        const float x = center_x + (float(item) - float(selected)) * width;
        const float s = std::max(0.0f, 1.0f - std::fabs(x) / kThumbVanish);
        page.set_visible(int(i), std::fabs(x) <= kThumbWindow);
        page.place(int(i), x, center_y + height * (1 - s) * 0.5f, width * s, height * s, int(255.0f * s * s * s));
        page.set_texture(int(i), textures[item]);
        ++item;
    }
}

}  // namespace nfsu::frontend
