#pragma once
// The people at the start line: crowd, flag girls and flag boys of one start scene. The original launches them with the
// scene (0x578880) and takes them away when it is over (0x47f150, Speed.exe 1.4). The camera and the cars of the scene
// are not built yet, so the crowd plays from the frame in which the countdown starts. docs/module-crowd.md.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "assets/animation_clip.h"
#include "assets/race_scenes.h"
#include "assets/skeleton.h"
#include "assets/track_stream.h"
#include "scene/skinned_figure.h"

namespace nfsu {

struct TrackInfo;

// Which start scene: a random one that fits the number of cars and the place on the grid (0x47bb10). With two players
// one that fits both, if there is one. No id if the list is empty.
std::optional<int> choose_start_scene(const RaceSceneLists& lists, size_t racers, const std::vector<int>& positions,
                                      uint32_t seed);

// The matrix from the scene to the world. angle is that of the start line marker, a quarter turn right of the driving
// direction (0x47cac0, 0x47cb50).
Mat4 start_scene_place(Vec3 start_line, float angle);

class Crowd {
public:
    // The parts of a scene as read from the files.
    struct Parts {
        RaceScene scene;
        std::vector<SceneFigure> figures;
        std::vector<Skeleton> skeletons;
        std::vector<AnimationClip> clips;
    };

    Crowd(Parts parts, const Mat4& place);

    // seconds since the countdown started. Moves everybody, without steps in between.
    void update(double seconds);

    // Empty when the scene is over.
    const std::vector<SkinnedFigure>& figures() const { return figures_; }
    // Figures of the scene whose clip or skeleton the files do not have.
    size_t missing() const { return missing_; }

private:
    struct Member {
        const Skeleton* skeleton = nullptr;
        const AnimationClip* clip = nullptr;
        double frames_per_second = 0;
    };

    RaceScene scene_;
    std::vector<Skeleton> skeletons_;
    std::vector<AnimationClip> clips_;
    std::vector<Member> members_;  // same order as figures_
    std::vector<SkinnedFigure> figures_;
    Pose pose_;
    size_t missing_ = 0;
};

// Tracks/STREAM<region>.BUN, which holds the blocks of the scenes.
std::string region_stream_path(const std::string& data_dir, const TrackInfo& track);

// Where the parts of a start scene lie. Only for the call, owns nothing.
struct CrowdFiles {
    std::string region_stream;
    const TrackStream& stream;
    const ChunkFile& trackb;
    const ChunkFile& ingameb;
};

// Reads one start scene of a track.
Crowd::Parts load_crowd(const CrowdFiles& files, int scene);

}  // namespace nfsu
