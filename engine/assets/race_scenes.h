#pragma once
// The scenes at the start and the end of a race: which one is shown, how long it runs and what stands around the start
// line in it (crowd, flag girls). Speed.exe 1.4: choice 0x47bb10, head of a scene 0x47b890, objects 0x5787e0.
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// One camera shot of a scene: string_hash of the clips that move it. The lens clip holds the focal length.
struct CameraCut {
    uint32_t translation = 0;
    uint32_t rotation = 0;
    uint32_t lens = 0;
};

// Head of a scene, chunk 0x34035 in its block of STREAM<region>.BUN. The times are frames of 1/30 s.
struct RaceScene {
    int id = 0;
    bool after_race = false;      // +0x60: plays at the finish line until the player leaves
    int frames = 0;               // +0x64, 0 after a race
    int race_frame = 0;           // +0x68: the race is on
    int countdown_frame = 0;      // +0x6c: the countdown starts here, 0 after a race
    std::vector<CameraCut> cuts;  // one after the other, together up to the countdown

    // Seconds per digit of the countdown, a third of the way to race_frame (0x47ef00). Nothing if the head has no
    // such time, as the scenes at the end of a race.
    std::optional<float> countdown_step() const;
};

// Nothing if the block holds no scene.
std::optional<RaceScene> load_race_scene(const ChunkFile& block);

// Chunk 0x34036 in Global/INGAMEB.BUN: twelve lists of scene ids. Which one counts before a race says start_scene_list.
struct RaceSceneLists {
    std::array<std::vector<int>, 12> lists;
};
RaceSceneLists load_race_scene_lists(const ChunkFile& ingameb);

// The list for a player who starts at this position (1 = first place of the grid) in a race of that many cars.
size_t start_scene_list(size_t racers, int position);
// The lists for the end of a race.
constexpr size_t kWonScenes = 10, kLostScenes = 11;

// A figure of a scene, chunk 0x3b300 in TRACKB<id>.lzc. The matrix is relative to the start line: x to the right,
// y in driving direction. After a race it is relative to the finish line and turned round.
struct SceneFigure {
    int scene = 0;
    Mat4 place;
    uint32_t model = 0;             // hashes of the solids
    uint32_t reflection_model = 0;  // 0: not in the reflection on the road
    uint32_t clip = 0;              // string_hash of the clip name
    uint32_t skeleton = 0;          // string_hash of the skeleton name
    float speed = 1;
};

std::vector<SceneFigure> load_scene_figures(const ChunkFile& trackb);

}  // namespace nfsu
