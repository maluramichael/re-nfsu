// -mode race, the scene at the finish line behind the pages after the race: race state 8 of the original (0x424160),
// which chooses it in 0x47bed0 and plays it from 0x47f680 on. docs/module-crowd.md, "After the race".
#include <algorithm>

#include "assets/race_scenes.h"
#include "assets/track_data.h"
#include "core/log.h"
#include "race_mode.h"

namespace nfsu::app {
namespace {

// 0x47cac0: only an open route has a finish line of its own.
const char* finish_line_name(bool open, bool reverse) {
    if (open) return reverse ? marker_name::BackwardFinishLine : marker_name::ForwardFinishLine;
    return reverse ? marker_name::BackwardStartLine : marker_name::ForwardStartLine;
}

}  // namespace

// The cars stand in the order of the result. A single player comes first, whatever the place (0x47c160).
std::vector<size_t> RaceSession::end_scene_places() const {
    std::vector<int> order = sim_->race().standings();
    if (!split()) std::stable_partition(order.begin(), order.end(), [](int racer) { return racer == 0; });
    std::vector<size_t> places(order.size());
    for (size_t i = 0; i < order.size(); ++i) places[size_t(order[i])] = i;
    return places;
}

void RaceSession::begin_end_scene() {
    if (net_race_) return;  // the others may still be driving (own rule)
    const std::optional<TrackMarker> line = line_on_ground(finish_line_name(sim_->race().config().open, reverse_));
    if (!line) return;
    try {
        const ChunkFile ingameb = ChunkFile::load(ingameb_path());
        const RacerStatus& me = sim_->race().racer(0);
        const std::optional<int> id = choose_end_scene(
            load_race_scene_lists(ingameb), {track_id_, sim_->racer_count(), players_, me.finish_place}, seed_);
        if (!id) return;
        const Mat4 place = end_scene_place(line->position, line->heading());
        Crowd::Parts parts = read_scene(sim_->track_info(), ingameb, *id);
        scene_ = ScenePlayback::create(parts, place, sim_->collision());
        if (!scene_) return;
        crowd_ = std::make_unique<Crowd>(std::move(parts), place);
        log_line("Race: end scene %d with %u people, place %d", *id, unsigned(crowd_->figures().size()),
                 me.finish_place);
    } catch (const std::exception& e) {
        log_line("Race: no scene after the race (%s)", e.what());
        return;
    }
    add_scene_cars(end_scene_places());
    views_[0].fx->camera_cut();
    play_scene(0);
}

}  // namespace nfsu::app
