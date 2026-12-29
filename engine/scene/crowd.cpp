#include "scene/crowd.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

#include "assets/track_data.h"
#include "core/file.h"
#include "core/xorshift.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

constexpr double kFramesPerSecond = 30;  // 0x6ffdbc
constexpr double kFigureSpeed = 0.5;     // 0x6cc7dc, in 0x579750 for a clip that comes with a skeleton
constexpr size_t kHipBone = 1;           // "Pelvis", 0x591e40 moves box and light of a figure along with it

// Scenes that do not come from a list, set at 0x68a7b0 to 0x68a7f0.
constexpr int kEndSceneAloneWon = 2322, kEndSceneAloneLost = 2326, kEndSceneSplitScreen = 2322;
constexpr int kTrackWithFixedEnd = 1104, kFixedWonScene = 2322, kFixedLostScene = 2323;

int random_scene(const std::vector<int>& scenes, uint32_t seed) {
    xorshift_next(seed);  // the first value would be the seed itself
    return scenes[xorshift_next(seed) % scenes.size()];
}

template <typename T>
const T* find_by_hash(const std::vector<T>& things, uint32_t hash) {
    const auto it = std::find_if(things.begin(), things.end(), [&](const T& t) { return t.name_hash == hash; });
    return it == things.end() ? nullptr : &*it;
}

}  // namespace

std::optional<int> choose_start_scene(const RaceSceneLists& lists, size_t racers, const std::vector<int>& positions,
                                      uint32_t seed) {
    std::vector<int> fitting;
    for (size_t p = 0; p < positions.size(); ++p) {
        const std::vector<int>& own = lists.lists[start_scene_list(racers, positions[p])];
        std::vector<int> both;
        std::copy_if(own.begin(), own.end(), std::back_inserter(both),
                     [&](int id) { return p == 0 || std::find(fitting.begin(), fitting.end(), id) != fitting.end(); });
        if (!both.empty()) fitting = std::move(both);
    }
    if (fitting.empty()) return std::nullopt;
    return random_scene(fitting, seed);
}

std::optional<int> choose_end_scene(const RaceSceneLists& lists, const RaceEnd& end, uint32_t seed) {
    const bool won = end.place == 1;
    if (end.humans > 1) return kEndSceneSplitScreen;
    // 0x47bf1c reads the place in the first row of the result table (0x777cc0).
    if (end.racers == 1) return won ? kEndSceneAloneWon : kEndSceneAloneLost;
    if (end.track_id == kTrackWithFixedEnd) return won ? kFixedWonScene : kFixedLostScene;
    const std::vector<int>& scenes = lists.lists[won ? kWonScenes : kLostScenes];
    if (scenes.empty()) return std::nullopt;
    return random_scene(scenes, seed);
}

Mat4 start_scene_place(Vec3 start_line, float angle) {
    Mat4 m = Mat4::identity();
    m.m[0][0] = m.m[1][1] = std::cos(angle);
    m.m[0][1] = std::sin(angle);
    m.m[1][0] = -m.m[0][1];
    m.m[3][0] = start_line.x;
    m.m[3][1] = start_line.y;
    m.m[3][2] = start_line.z;
    return m;
}

Mat4 end_scene_place(Vec3 finish_line, float angle) {
    return start_scene_place(finish_line, angle + camera::kPi);
}

Crowd::Crowd(Parts parts, const Mat4& place)
    : scene_(parts.scene), skeletons_(std::move(parts.skeletons)), clips_(std::move(parts.clips)) {
    for (const SceneFigure& f : parts.figures) {
        const Skeleton* skeleton = find_by_hash(skeletons_, f.skeleton);
        const AnimationClip* clip = find_by_hash(clips_, f.clip);
        if (!skeleton || !clip || skeleton->bone_count() <= kHipBone || clip->frames == 0) {
            ++missing_;
            continue;
        }
        members_.push_back({skeleton, clip, kFramesPerSecond * kFigureSpeed * double(f.speed)});
        figures_.push_back({f.model, f.reflection_model, f.place * place, {}, {}});
    }
    update(0);
}

void Crowd::update(double seconds) {
    const double scene_seconds = scene_.countdown_frame / kFramesPerSecond + seconds;
    if (!scene_.after_race && scene_seconds * kFramesPerSecond >= scene_.frames) {
        figures_.clear();
        members_.clear();
        return;
    }
    for (size_t i = 0; i < members_.size(); ++i) {
        const Member& m = members_[i];
        // The clips repeat (0x47b290). There the time falls back to 0, so a loop is up to one picture longer.
        const double frame = std::fmod(scene_seconds * m.frames_per_second, double(m.clip->frames));
        pose_ = m.skeleton->rest;
        m.clip->sample(frame, pose_);
        const std::vector<Mat4> frames = bone_frames(*m.skeleton, pose_);
        const Mat4& hip = frames[kHipBone];
        figures_[i].center = {hip.m[3][0], hip.m[3][1], hip.m[3][2]};
        figures_[i].bones = skin_matrices(*m.skeleton, frames);
    }
}

std::string region_stream_path(const std::string& data_dir, const TrackInfo& track) {
    return path_join(path_join(data_dir, "Tracks"), "STREAM" + track.region + ".BUN");
}

Crowd::Parts load_crowd(const CrowdFiles& files, int scene) {
    const std::vector<StreamRow>& rows = files.stream.rows;
    const auto row =
        std::find_if(rows.begin(), rows.end(), [&](const StreamRow& r) { return r.id == scene && r.file_index == 1; });
    if (row == rows.end())
        throw std::runtime_error(files.trackb.name() + ": no block for scene " + std::to_string(scene));
    const ChunkFile block =
        ChunkFile::from_bytes(read_file_range(files.region_stream, row->offset, row->size), row->name);

    Crowd::Parts parts;
    const std::optional<RaceScene> head = load_race_scene(block);
    if (!head) throw std::runtime_error(files.region_stream + ": scene " + std::to_string(scene) + " without a head");
    parts.scene = *head;
    for (const SceneFigure& f : load_scene_figures(files.trackb))
        if (f.scene == scene) parts.figures.push_back(f);
    parts.skeletons = load_skeletons(files.ingameb);
    parts.clips = load_animation_clips(block);
    return parts;
}

}  // namespace nfsu
