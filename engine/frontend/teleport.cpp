#include "frontend/teleport.h"

#include "core/file.h"

namespace nfsu {
namespace {

using frontend::RaceMode;

const char* mode_label(RaceMode mode) {
    switch (mode) {
        case RaceMode::Sprint:
            return "Sprint";
        case RaceMode::LapKnockout:
            return "Knockout";
        case RaceMode::FreeRun:
            return "Free run";
        case RaceMode::Drag:
            return "Drag";
        case RaceMode::Drift:
            return "Drift";
        default:
            return "Circuit";
    }
}

std::string track_name(const std::vector<frontend::TrackInfo>& table, int id) {
    for (const frontend::TrackInfo& t : table)
        if (t.id == id) return t.internal_name;
    return "Track " + std::to_string(id);
}

}  // namespace

std::vector<TeleportTrack> teleport_tracks(const std::vector<frontend::TrackInfo>& table, const std::string& data_dir) {
    std::vector<TeleportTrack> out;
    for (const frontend::TrackInfo& t : table) {
        TrackInfo race_file;
        race_file.id = static_cast<int16_t>(t.id);
        if (!file_exists(path_join(data_dir, race_file.trackb_path()))) continue;
        const size_t before = out.size();
        const auto add = [&](RaceMode mode) {
            out.push_back({t.id, mode, std::to_string(t.id) + " " + mode_label(mode) + ": " + t.internal_name});
        };
        for (const RaceMode mode : {RaceMode::Circuit, RaceMode::Sprint, RaceMode::LapKnockout, RaceMode::FreeRun,
                                    RaceMode::Drag, RaceMode::Drift})
            if (t.allows(mode)) add(mode);
        if (out.size() == before) add(RaceMode::Circuit);
    }
    return out;
}

std::string teleport_event_label(const CareerEvent& event, const std::vector<frontend::TrackInfo>& table) {
    const std::string name = event.stages.empty() ? "" : track_name(table, event.stages.front().track);
    return std::to_string(event.id) + " " + career_mode_event_name(event.mode) + ": " + name;
}

const char* race_event_name(RaceMode mode) {
    switch (mode) {
        case RaceMode::Sprint:
            return "sprint";
        case RaceMode::LapKnockout:
            return "knockout";
        case RaceMode::FreeRun:
            return "freerun";
        case RaceMode::Drag:
            return "drag";
        case RaceMode::Drift:
            return "drift";
        default:
            return "circuit";
    }
}

Career teleport_career(const Career& own, TeleportKit kit, const std::string& start_car, int start_price) {
    Career c = own;
    if (kit == TeleportKit::NewGame || c.car().empty()) c.new_game(start_car, own.difficulty(), start_price);
    if (kit == TeleportKit::Everything) c.install_all_upgrades();
    return c;
}

}  // namespace nfsu
