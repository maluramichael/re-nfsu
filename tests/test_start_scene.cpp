// The scenes before the countdown and after the race (scene/scene_playback.h): packing of their clips, camera and cars
// of every scene.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "assets/clip_codecs.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "race_scene_ids.h"
#include "scene/scene_playback.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

template <typename T>
void put(std::vector<uint8_t>& bytes, T value) {
    const auto* p = reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(T));
}

float distance(Vec3 a, Vec3 b) {
    return std::sqrt(dot(a - b, a - b));
}

bool near_to(std::optional<float> value, float expected) {
    return value && std::fabs(*value - expected) < 0.0001f;
}

std::set<int> all_start_scenes(const ChunkFile& ingameb) {
    const RaceSceneLists lists = load_race_scene_lists(ingameb);
    std::set<int> scenes;
    for (size_t i = 0; i < 10; ++i) scenes.insert(lists.lists[i].begin(), lists.lists[i].end());
    return scenes;
}

// The most cars a race can have in which this scene is shown.
size_t most_cars(const RaceSceneLists& lists, int scene) {
    size_t most = 0;
    for (size_t racers = 1; racers <= ScenePlayback::kMostCars; ++racers)
        for (int position = 1; position <= int(racers); ++position) {
            const std::vector<int>& list = lists.lists[start_scene_list(racers, position)];
            if (std::find(list.begin(), list.end(), scene) != list.end()) most = racers;
        }
    return most;
}

struct TrackFiles {
    std::string region_stream;
    ChunkFile trackb;
    TrackStream stream;
};

TrackFiles open_track(const std::string& game_dir, const TrackInfo& info) {
    ChunkFile trackb = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(info.id) + ".lzc"));
    TrackStream stream = load_track_stream(trackb, info.id);
    return {region_stream_path(game_dir, info), std::move(trackb), std::move(stream)};
}

// What the camera did in one scene, in steps of 1/30 s.
struct CameraPath {
    float length = 0, lowest = 1e9f, highest = -1e9f;
    int narrowest = 65536, widest = 0;
    bool finite = true;
};

CameraPath play_camera(ScenePlayback& scene) {
    CameraPath path;
    Vec3 before = scene.camera().eye;
    while (!scene.over()) {
        scene.update(1.0 / 30);
        const CameraView& c = scene.camera();
        path.length += distance(c.eye, before);
        path.lowest = std::min(path.lowest, c.eye.z);
        path.highest = std::max(path.highest, c.eye.z);
        path.narrowest = std::min(path.narrowest, int(c.fov));
        path.widest = std::max(path.widest, int(c.fov));
        path.finite = path.finite && std::isfinite(dot(c.eye, c.target)) && distance(c.eye, c.target) > 0.99f;
        before = c.eye;
    }
    return path;
}

// Plays the scene to its end.
void check_cars_end_on(const std::vector<StartPose>& grid, ScenePlayback& scene, size_t cars, const std::string& name) {
    // The clips end up to 1.2 m beside the grid of the track; the race then shows the cars on their places (0x47c9e0).
    constexpr float kMostBeside = 1.25f, kMostTurned = 0.05f;
    std::array<Vec3, ScenePlayback::kMostCars> first{};
    for (size_t i = 0; i < first.size(); ++i)
        if (scene.car(i)) first[i] = scene.car(i)->position;
    scene.update(scene.length());
    for (size_t i = 0; i < cars; ++i) {
        const ScenePlayback::Car* car = scene.car(i);
        check(car != nullptr, name + " moves car " + std::to_string(i + 1));
        if (!car) continue;
        const Vec3 place{grid[i].position.x, grid[i].position.y, car->position.z};
        const float beside = distance(car->position, place);
        const float turned = std::remainder(car->heading - grid[i].heading, 6.2831853f);
        char got[160];
        std::snprintf(got, sizeof(got), " car %zu rolls %.1f m, ends %.2f m and %.3f rad beside its place", i + 1,
                      distance(first[i], car->position), beside, turned);
        check(beside < kMostBeside && std::fabs(turned) < kMostTurned, name + got);
    }
}

}  // namespace

NFSU_TEST(start_scene_clip_packing) {
    // Packing 10 with steps of 16 bits: two channels, three frames.
    std::vector<uint8_t> b;
    put<uint16_t>(b, 10);
    put<uint16_t>(b, 0);
    put<uint32_t>(b, 16);  // the keys
    put<uint16_t>(b, 3);   // frames
    put<uint16_t>(b, 20);  // channels
    put<uint16_t>(b, 21);
    put<uint16_t>(b, 0);
    put<uint16_t>(b, 2);  // floats
    put<uint8_t>(b, 16);  // bits
    put<uint8_t>(b, 0);
    for (const float f : {-1.0f, 0.5f, 10.0f, 0.0f, 0.25f, -2.0f}) put<float>(b, f);  // smallest step, unit, first
    for (const int step : {4, 0, 1000, 8}) put(b, uint16_t(step));

    std::vector<ClipTrack> tracks;
    check(clip_codec::append_tracks({b.data(), b.size()}, 0, tracks) && tracks.size() == 2, "two channels");
    check(tracks[0].channel == 20 && tracks[0].keys == std::vector<float>{10, 11, 510}, "steps of 16 bits add up");
    check(tracks[1].channel == 21 && tracks[1].keys == std::vector<float>{-2, -2, 0}, "each channel has its own steps");
    b.pop_back();
    bool thrown = false;
    try {
        (void)clip_codec::append_tracks({b.data(), b.size()}, 0, tracks);
    } catch (const std::exception&) {
        thrown = true;
    }
    check(thrown, "a clip that is cut off is refused");
}

NFSU_TEST(start_scene_countdown_step) {
    RaceScene scene;
    check(!scene.countdown_step(), "a scene at the end of a race has no countdown");
    scene.frames = 215;
    scene.race_frame = 75;
    check(near_to(scene.countdown_step(), 75 / 90.0f), "a countdown from the first frame on, as in scene 2338");
    scene.race_frame = 216;
    check(!scene.countdown_step(), "a race that starts after the end of its scene");
    scene.race_frame = 75;
    scene.countdown_frame = 75;
    check(!scene.countdown_step(), "a countdown without length");
}

// The heads of the files, in every region.
NFSU_TEST_DATA(start_scene_countdown_of_the_files) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    const std::map<int, int> known = {{2301, 328 - 202}, {2302, 285 - 195}, {2335, 208 - 137}};  // frames
    std::set<std::string> regions;
    for (const TrackInfo& info : load_track_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")))) {
        if (!file_exists(path_join(game_dir, "Tracks/TRACKB" + std::to_string(info.id) + ".lzc")) ||
            !file_exists(region_stream_path(game_dir, info)) || !regions.insert(info.region).second)
            continue;
        const TrackFiles track = open_track(game_dir, info);
        for (const int id : all_start_scenes(ingameb)) {
            const RaceScene scene = load_crowd({track.region_stream, track.stream, track.trackb, ingameb}, id).scene;
            const std::optional<float> step = scene.countdown_step();
            const float length = 3 * step.value_or(0);
            char got[80];
            std::snprintf(got, sizeof(got), " scene %d: countdown of %.2f s", id, length);
            // 1.7 s alone on the grid (2331, 2332), 5.1 s in 2305.
            check(length > 1.6f && length < 5.2f, info.region + got);
            const auto frames = known.find(id);
            if (frames != known.end()) check(near_to(step, float(frames->second) / 90), info.region + got);
        }
    }
    check(!regions.empty(), "at least one region");
}

NFSU_TEST_DATA(start_scene_countdown_of_the_race) {
    for (const std::optional<float> step : {std::optional<float>(), std::optional<float>(1.4f)}) {
        RaceSetup setup;
        setup.track_id = 1102;
        setup.countdown_step = step;
        RaceSimulation sim(game_dir, setup);
        double seconds = 0;
        while (sim.race().state() == RaceState::Countdown && seconds < 10) {
            sim.update(RaceSimulation::kStep);
            seconds += RaceSimulation::kStep;
        }
        const double expected = 3 * double(step.value_or(0.9f));
        check(std::fabs(seconds - expected) < 0.05, "GO after " + std::to_string(seconds) + " s");
    }
}

// The scene is chosen before the cars exist. In a drag race the four places are dealt to the cars.
NFSU_TEST_DATA(start_scene_places_known_before_the_race) {
    for (const uint32_t seed : {1u, 2u, 3u, 4u, 5u}) {
        RaceSetup setup;
        setup.track_id = 1201;
        setup.mode = DriveMode::Drag;
        setup.seed = seed;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE", "GOLF"};
        const RaceSimulation sim(game_dir, setup);
        check(race_cars(setup).size() == 4 && sim.racer_count() == 4, "four cars at most");
        const std::vector<StartPose> grid = sim.race().grid(4);
        const std::vector<int> slots = grid_slots(setup, 4);
        for (size_t i = 0; i < slots.size(); ++i) {
            const Vec3 car = sim.racer(i).vehicle->position(), place = grid[size_t(slots[i])].position;
            check(std::hypot(car.x - place.x, car.y - place.y) < 0.1f,
                  "seed " + std::to_string(seed) + ": car " + std::to_string(i) + " on its place");
        }
    }
}

NFSU_TEST_DATA(start_scene_all_cameras) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    const std::set<int> scenes = all_start_scenes(ingameb);
    const FlatGround ground(0);
    std::set<std::string> regions;
    int played = 0;
    for (const TrackInfo& info : load_track_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")))) {
        if (!file_exists(path_join(game_dir, "Tracks/TRACKB" + std::to_string(info.id) + ".lzc")) ||
            !file_exists(region_stream_path(game_dir, info)) || !regions.insert(info.region).second)
            continue;
        const TrackFiles track = open_track(game_dir, info);
        for (const int id : scenes) {
            const Crowd::Parts parts = load_crowd({track.region_stream, track.stream, track.trackb, ingameb}, id);
            const auto scene = ScenePlayback::create(parts, Mat4::identity(), ground);
            const std::string name = info.region + " scene " + std::to_string(id);
            check((scene != nullptr) == (parts.scene.countdown_frame > 0), name + ": has a camera");
            if (!scene) continue;
            ++played;
            const CameraPath path = play_camera(*scene);
            char got[160];
            std::snprintf(got, sizeof(got), ": %.1f s, camera moves %.1f m, height %.2f to %.2f, field %d to %d",
                          scene->length(), path.length, path.lowest, path.highest, path.narrowest, path.widest);
            check(path.finite && path.length > 1 && path.lowest > 0 && path.highest < 30 && path.narrowest > 0x800 &&
                      path.widest < 0x6000,
                  name + got);
        }
    }
    check(played > 20, std::to_string(played) + " scenes with a camera");
}

NFSU_TEST_DATA(end_scene_all_cameras) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    const std::vector<TrackInfo> infos = load_track_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const auto info = std::find_if(infos.begin(), infos.end(), [](const TrackInfo& t) { return t.id == 1001; });
    const TrackFiles track = open_track(game_dir, *info);
    const FlatGround ground(0);
    for (const int id : test::all_end_scenes(load_race_scene_lists(ingameb))) {
        const Crowd::Parts parts = load_crowd({track.region_stream, track.stream, track.trackb, ingameb}, id);
        const auto scene = ScenePlayback::create(parts, Mat4::identity(), ground);
        const std::string name = "end scene " + std::to_string(id);
        check(scene != nullptr, name + " has a camera");
        if (!scene) continue;
        const Vec3 begin = scene->camera().eye;
        scene->update(5);
        check(distance(scene->camera().eye, begin) > 0.3f, name + ": the camera moves");
        scene->update(60);
        const Vec3 rest = scene->camera().eye;
        check(std::isfinite(dot(rest, rest)) && rest.z > 0, name + ": the camera is above the ground");
        scene->update(1);
        check(distance(scene->camera().eye, rest) < 0.001f && !scene->over(), name + ": stands still and has no end");
        check(scene->car(0) != nullptr, name + " has a place for the player");
    }
}

NFSU_TEST_DATA(start_scene_cars_reach_the_grid) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    const RaceSceneLists lists = load_race_scene_lists(ingameb);
    for (const bool reverse : {false, true}) {
        RaceSetup setup;
        setup.track_id = 1001;
        setup.reverse = reverse;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        const RaceSimulation sim(game_dir, setup);
        const TrackMarker* line =
            sim.track().marker(reverse ? marker_name::BackwardStartLine : marker_name::ForwardStartLine);
        check(line != nullptr, "the track has a start line");
        if (!line) return;
        const TrackFiles track = open_track(game_dir, sim.track_info());
        const std::vector<StartPose> grid = sim.race().grid(4);
        for (const int id : all_start_scenes(ingameb)) {
            const Crowd::Parts parts = load_crowd({track.region_stream, track.stream, track.trackb, ingameb}, id);
            const auto scene =
                ScenePlayback::create(parts, start_scene_place(line->position, line->heading()), sim.collision());
            if (!scene) continue;
            check_cars_end_on(grid, *scene, most_cars(lists, id), (reverse ? "backwards " : "") + std::to_string(id));
        }
    }
}

// The scene only reads the race. The whole program: start_scene_same_race_in_the_program.
NFSU_TEST_DATA(start_scene_leaves_the_race_alone) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    uint32_t hashes[2] = {};
    for (const bool with_scene : {false, true}) {
        RaceSetup setup;
        setup.track_id = 1102;
        setup.autodrive = true;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        RaceSimulation sim(game_dir, setup);
        if (with_scene) {
            const TrackFiles track = open_track(game_dir, sim.track_info());
            const TrackMarker* line = sim.track().marker(marker_name::ForwardStartLine);
            check(line != nullptr, "the track has a start line");
            if (!line) return;
            const auto scene =
                ScenePlayback::create(load_crowd({track.region_stream, track.stream, track.trackb, ingameb}, 2302),
                                      start_scene_place(line->position, line->heading()), sim.collision());
            while (!scene->over()) scene->update(1.0 / 60);
        }
        for (int i = 0; i < 60 * 30; ++i) sim.update(RaceSimulation::kStep);
        hashes[with_scene] = sim.state_hash();
    }
    check(hashes[0] == hashes[1], "the same race after 30 s, with and without the scene");
}
