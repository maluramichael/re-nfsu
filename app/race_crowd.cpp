// -mode race, the people at the start and the finish line (scene/crowd.h).
#include <algorithm>

#include "assets/race_scenes.h"
#include "assets/track_data.h"
#include "assets/track_stream.h"
#include "core/file.h"
#include "core/log.h"
#include "race_mode.h"
#include "scene/crowd.h"

namespace nfsu::app {
namespace {

// By racer, 1 = first place of the grid. Two or three cars of a drag race stand on some of its four places; those
// beyond the number of cars count as the last one (a guess).
std::vector<int> start_positions(const RaceSetup& setup, int racers) {
    std::vector<int> positions = grid_slots(setup, racers);
    for (int& p : positions) p = (std::min)(p + 1, racers);
    return positions;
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

Crowd::Parts RaceSession::read_scene(const TrackInfo& track, const ChunkFile& ingameb, int scene) const {
    const std::string& data = ctx_.options.data_dir;
    const ChunkFile trackb = ChunkFile::load(path_join(data, track.trackb_path()));
    const TrackStream stream = load_track_stream(trackb, track.id);
    return load_crowd({region_stream_path(data, track), stream, trackb, ingameb}, scene);
}

std::optional<Crowd::Parts> RaceSession::load_start_people(const RaceSetup& setup) const {
    try {
        const ChunkFile ingameb = ChunkFile::load(ingameb_path());
        const size_t racers = race_cars(setup).size();
        std::vector<int> humans = start_positions(setup, int(racers));
        humans.resize(setup.second_car.empty() ? 1 : 2);
        const std::optional<int> scene = choose_start_scene(load_race_scene_lists(ingameb), racers, humans, setup.seed);
        if (!scene) return std::nullopt;

        const std::vector<TrackInfo> tracks =
            load_track_infos(ChunkFile::load(path_join(path_join(ctx_.options.data_dir, "Global"), "GLOBALB.BUN")));
        const TrackInfo* track = find_track(tracks, setup.track_id);
        if (!track) return std::nullopt;  // RaceSimulation reports it
        return read_scene(*track, ingameb, *scene);
    } catch (const std::exception& e) {
        log_line("Race: no people at the start line (%s)", e.what());
        return std::nullopt;
    }
}

void RaceSession::place_start_crowd(Crowd::Parts people, const RaceSetup& setup, bool with_scene) {
    const std::optional<TrackMarker> line =
        line_on_ground(reverse_ ? marker_name::BackwardStartLine : marker_name::ForwardStartLine);
    if (!line) return;
    const Mat4 place = start_scene_place(line->position, line->heading());
    if (with_scene) begin_start_scene(people, place, start_positions(setup, int(sim_->racer_count())));
    const int scene = people.scene.id;
    crowd_ = std::make_unique<Crowd>(std::move(people), place);
    update_crowd();
    log_line("Race: start scene %d with %u people, %u without clip or skeleton, %.2f s per digit", scene,
             unsigned(crowd_->figures().size()), unsigned(crowd_->missing()),
             double(sim_->race().config().countdown_step));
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
