// -mode race, the people at the start line (scene/crowd.h).
#include <algorithm>

#include "assets/race_scenes.h"
#include "assets/track_data.h"
#include "core/file.h"
#include "core/log.h"
#include "race_mode.h"
#include "scene/crowd.h"

namespace nfsu::app {
namespace {

// 1 = first place of the grid.
int grid_position(const std::vector<StartPose>& grid, Vec3 car) {
    const auto distance = [&](const StartPose& p) { return dot(p.position - car, p.position - car); };
    const auto nearest = std::min_element(
        grid.begin(), grid.end(), [&](const StartPose& a, const StartPose& b) { return distance(a) < distance(b); });
    return int(nearest - grid.begin()) + 1;
}

}  // namespace

void RaceSession::load_start_crowd(uint32_t seed) {
    const std::string& data = ctx_.options.data_dir;
    const TrackMarker* line =
        sim_->track().marker(reverse_ ? marker_name::BackwardStartLine : marker_name::ForwardStartLine);
    if (!line) return;
    try {
        const ChunkFile ingameb = ChunkFile::load(path_join(path_join(data, "Global"), "INGAMEB.BUN"));
        const std::vector<StartPose> grid = sim_->race().grid(int(sim_->racer_count()));
        std::vector<int> positions;
        positions.reserve(players_);
        for (size_t p = 0; p < players_; ++p)
            positions.push_back(grid_position(grid, sim_->racer(p).vehicle->position()));
        const std::optional<int> scene =
            choose_start_scene(load_race_scene_lists(ingameb), sim_->racer_count(), positions, seed);
        if (!scene) return;

        const ChunkFile trackb =
            ChunkFile::load(path_join(path_join(data, "Tracks"), "TRACKB" + std::to_string(track_id_) + ".lzc"));
        Vec3 origin = line->position;
        SurfaceHit ground;
        if (sim_->collision().surface_below(origin, ground)) origin.z = ground.height;
        crowd_ = std::make_unique<Crowd>(
            load_crowd({region_stream_path(data, sim_->track_info()), city_->stream(), trackb, ingameb}, *scene),
            start_scene_place(origin, line->heading()));
        log_line("Race: start scene %d with %u people, %u without clip or skeleton", *scene,
                 unsigned(crowd_->figures().size()), unsigned(crowd_->missing()));
    } catch (const std::exception& e) {
        log_line("Race: no people at the start line (%s)", e.what());
    }
}

void RaceSession::update_crowd() {
    if (crowd_) crowd_->update(countdown_begin_ > 0 ? clock_ - countdown_begin_ : 0);
}

}  // namespace nfsu::app
