// The people at the start line: skeletons and clips (assets/skeleton.h, assets/animation_clip.h), the start scenes
// (assets/race_scenes.h) and the crowd made of them (scene/crowd.h).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "assets/clip_codecs.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "scene/crowd.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

bool close_to(float a, float b, float tolerance = 1e-4f) {
    return std::fabs(a - b) <= tolerance;
}

float difference(const Mat4& a, const Mat4& b) {
    float most = 0;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) most = std::max(most, std::fabs(a.m[i][j] - b.m[i][j]));
    return most;
}

template <typename T>
void put(std::vector<uint8_t>& bytes, T value) {
    const auto* p = reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(T));
}

struct TrackFiles {
    TrackInfo info;
    ChunkFile trackb;
    TrackStream stream;
};

TrackFiles open_track(const std::string& game_dir, const TrackInfo& info) {
    ChunkFile trackb = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(info.id) + ".lzc"));
    TrackStream stream = load_track_stream(trackb, info.id);
    return {info, std::move(trackb), std::move(stream)};
}

std::vector<TrackInfo> track_infos(const std::string& game_dir) {
    return load_track_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
}

TrackFiles open_track_1001(const std::string& game_dir) {
    const std::vector<TrackInfo> infos = track_infos(game_dir);
    return open_track(game_dir, *std::find_if(infos.begin(), infos.end(), [](const auto& t) { return t.id == 1001; }));
}

}  // namespace

NFSU_TEST(crowd_clip_between_two_keys) {
    AnimationClip clip;
    clip.frames = 2;
    clip.tracks.push_back({8, 3, {0, 0, 0, 2, 4, 6}});
    clip.tracks.push_back({4, 4, {0, 0, 0, 1, 0, 0, 1, 0}});
    clip.tracks.push_back({100, 1, {5}});  // a channel the pose does not have
    Pose pose(pose_channel::kPerBone, 0.0f);
    clip.sample(0.5f, pose);
    check(close_to(pose[8], 1) && close_to(pose[9], 2) && close_to(pose[10], 3),
          "translation half way between two keys");
    check(close_to(pose[6], std::sqrt(0.5f)) && close_to(pose[7], std::sqrt(0.5f)), "a rotation keeps the length 1");
    clip.sample(7, pose);
    check(close_to(pose[8], 2), "behind the last key the last one stays");
}

NFSU_TEST(crowd_clip_scalar_packing) {
    // Packing 21: one moving channel with three keys in blocks of two, one still channel.
    std::vector<uint8_t> b;
    put<uint16_t>(b, 21);
    put<uint16_t>(b, 0);
    put<uint32_t>(b, 48);  // list of the moving channels
    put<uint32_t>(b, 0);   // no list of times
    put<uint16_t>(b, 3);   // keys
    put<uint16_t>(b, 1);   // moving
    put<uint8_t>(b, 1);    // shift
    put<uint8_t>(b, 1);    // still
    put<uint16_t>(b, 0);
    put<float>(b, 10);  // smallest value, range
    put<float>(b, 4);
    put<uint16_t>(b, 65535);  // the distances start at + range and go on by twice the range
    put<uint16_t>(b, 65535);
    put<uint16_t>(b, 0);  // block 1: key 10, then a distance of 4 + 0
    put<uint16_t>(b, 0);
    put<uint16_t>(b, 65535);  // block 2: key 14
    put<uint16_t>(b, 33);     // still channel and its value
    put<float>(b, 7);
    check(b.size() == 44, "the sample is laid out as planned");
    b.resize(48);
    put<uint16_t>(b, 32);

    std::vector<ClipTrack> tracks;
    check(clip_codec::append_tracks({b.data(), b.size()}, 0, tracks) && tracks.size() == 2, "two channels");
    check(tracks[0].channel == 32 && tracks[0].key_count() == 3, "the moving channel has every key");
    check(close_to(tracks[0].keys[0], 10) && close_to(tracks[0].keys[1], 14) && close_to(tracks[0].keys[2], 14),
          "keys and the distance between them");
    check(tracks[1].channel == 33 && tracks[1].keys == std::vector<float>{7}, "the still channel has one key");
}

NFSU_TEST(crowd_start_scene_choice) {
    RaceSceneLists lists;
    lists.lists[1] = {2301, 2302, 2303};
    lists.lists[2] = {2303, 2304};
    lists.lists[9] = {2331};
    check(choose_start_scene(lists, 1, {1}, 5) == 2331, "alone on the grid");
    std::set<int> seen;
    for (uint32_t seed = 0; seed < 50; ++seed) seen.insert(*choose_start_scene(lists, 4, {1}, seed));
    check(seen == std::set<int>{2301, 2302, 2303}, "every scene of the list comes up");
    check(choose_start_scene(lists, 4, {1}, 7) == choose_start_scene(lists, 4, {1}, 7), "same seed, same scene");
    check(choose_start_scene(lists, 4, {1, 2}, 9) == 2303, "two players get a scene that fits both");
    check(!choose_start_scene(lists, 2, {1}, 5), "no scene without a list");
}

NFSU_TEST(crowd_place_at_the_start_line) {
    // The marker lies a quarter turn right of the driving direction. Here the race goes along + x.
    const Mat4 m = start_scene_place({10, 20, 3}, -1.5707963f);
    const Vec3 ahead = {m.m[1][0], m.m[1][1], m.m[1][2]};
    check(close_to(ahead.x, 1) && close_to(ahead.y, 0), "y of the scene is the driving direction");
    check(close_to(m.m[3][0], 10) && close_to(m.m[3][1], 20) && close_to(m.m[3][2], 3), "the scene starts at the line");
}

NFSU_TEST_DATA(crowd_skeletons) {
    const std::vector<Skeleton> skeletons = load_skeletons(ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN")));
    check(skeletons.size() == 8, std::to_string(skeletons.size()) + " skeletons (expected 8)");
    for (const Skeleton& s : skeletons) {
        float most = 0;
        for (const Mat4& m : skin_matrices(s, bone_frames(s, s.rest)))
            most = std::max(most, difference(m, Mat4::identity()));
        check(most < 1e-3f, "in the rest pose no vertex moves");
    }
}

NFSU_TEST_DATA(crowd_bones_move) {
    const TrackFiles track = open_track_1001(game_dir);
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    Crowd crowd(load_crowd({region_stream_path(game_dir, track.info), track.stream, track.trackb, ingameb}, 2302),
                Mat4::identity());
    check(crowd.figures().size() == 14, "14 people in scene 2302");
    const std::vector<SkinnedFigure> before = crowd.figures();
    crowd.update(1.0);
    size_t moved = 0;
    for (size_t i = 0; i < before.size(); ++i) {
        float most = 0;
        for (size_t b = 0; b < before[i].bones.size(); ++b)
            most = std::max(most, difference(before[i].bones[b], crowd.figures()[i].bones[b]));
        if (most > 0.01f) ++moved;
    }
    check(moved == before.size(), std::to_string(moved) + " of 14 people moved within a second");
    crowd.update(0.0);
    check(difference(before[0].bones[5], crowd.figures()[0].bones[5]) == 0, "the same time gives the same pose");
    crowd.update(60.0);
    check(crowd.figures().empty(), "after the scene nobody stands there");
}

// Every start scene of every region: all have their clip and skeleton, and nobody is torn apart.
NFSU_TEST_DATA(crowd_all_start_scenes) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    const RaceSceneLists lists = load_race_scene_lists(ingameb);
    std::set<int> scenes;
    for (size_t i = 0; i < 10; ++i) scenes.insert(lists.lists[i].begin(), lists.lists[i].end());
    check(scenes.size() > 20, std::to_string(scenes.size()) + " start scenes");

    std::set<std::string> regions;
    for (const TrackInfo& info : track_infos(game_dir)) {
        if (!file_exists(path_join(game_dir, "Tracks/TRACKB" + std::to_string(info.id) + ".lzc"))) continue;
        if (!file_exists(path_join(game_dir, "Tracks/STREAM" + info.region + ".BUN"))) continue;
        if (!regions.insert(info.region).second) continue;
        const TrackFiles track = open_track(game_dir, info);
        for (const int scene : scenes) {
            const std::string name = info.region + " scene " + std::to_string(scene);
            Crowd crowd(load_crowd({region_stream_path(game_dir, info), track.stream, track.trackb, ingameb}, scene),
                        Mat4::identity());
            check(!crowd.figures().empty() && crowd.missing() == 0, name + ": everybody has a clip and a skeleton");
            crowd.update(0.7);
            const auto upright = [](const SkinnedFigure& f) { return f.center.z > 0.2f && f.center.z < 1.3f; };
            check(std::all_of(crowd.figures().begin(), crowd.figures().end(), upright),
                  name + ": every hip is above the ground");
        }
    }
    check(!regions.empty(), "at least one region");
}
