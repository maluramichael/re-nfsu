// -mode race, the people at the start and the finish line (scene/crowd.h).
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

// The marker of the start or finish line with its origin on the ground.
std::optional<TrackMarker> RaceSession::line_on_ground(const char* name) const {
    const TrackMarker* marker = sim_->track().marker(name);
    if (!marker) return std::nullopt;
    TrackMarker line = *marker;
    SurfaceHit ground;
    if (sim_->collision().surface_below(line.position, ground)) line.position.z = ground.height;
    return line;
}

std::string RaceSession::ingameb_path() const {
    return path_join(path_join(ctx_.options.data_dir, "Global"), "INGAMEB.BUN");
}

Crowd::Parts RaceSession::read_scene(const ChunkFile& ingameb, int scene) const {
    const std::string& data = ctx_.options.data_dir;
    const ChunkFile trackb =
        ChunkFile::load(path_join(path_join(data, "Tracks"), "TRACKB" + std::to_string(track_id_) + ".lzc"));
    return load_crowd({region_stream_path(data, sim_->track_info()), city_->stream(), trackb, ingameb}, scene);
}

void RaceSession::load_start_crowd(bool with_scene) {
    const std::optional<TrackMarker> line =
        line_on_ground(reverse_ ? marker_name::BackwardStartLine : marker_name::ForwardStartLine);
    if (!line) return;
    try {
        const ChunkFile ingameb = ChunkFile::load(ingameb_path());
        const std::vector<StartPose> grid = sim_->race().grid(int(sim_->racer_count()));
        std::vector<int> positions;
        positions.reserve(sim_->racer_count());
        for (size_t k = 0; k < sim_->racer_count(); ++k)
            positions.push_back(grid_position(grid, sim_->racer(k).vehicle->position()));
        const std::vector<int> humans(positions.begin(), positions.begin() + std::ptrdiff_t(players_));
        const std::optional<int> scene =
            choose_start_scene(load_race_scene_lists(ingameb), sim_->racer_count(), humans, seed_);
        if (!scene) return;

        const Mat4 place = start_scene_place(line->position, line->heading());
        Crowd::Parts parts = read_scene(ingameb, *scene);
        if (with_scene) begin_start_scene(parts, place, positions);
        crowd_ = std::make_unique<Crowd>(std::move(parts), place);
        update_crowd();
        log_line("Race: start scene %d with %u people, %u without clip or skeleton", *scene,
                 unsigned(crowd_->figures().size()), unsigned(crowd_->missing()));
    } catch (const std::exception& e) {
        log_line("Race: no people at the start line (%s)", e.what());
    }
}

void RaceSession::update_crowd() {
    if (!crowd_) return;
    if (post_)
        crowd_->update(scene_->seconds());
    else if (scene_)
        crowd_->update(scene_->seconds() - scene_->length());
    else
        crowd_->update(countdown_begin_ > 0 ? clock_ - countdown_begin_ : 0);
}

}  // namespace nfsu::app
