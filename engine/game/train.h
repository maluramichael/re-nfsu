#pragma once
// The train that crosses the drag strip of track 1201 in front of the finish. It stands still until a player comes near
// and starts so that both meet at the road. Speed.exe 1.4: start 0x4281e0, way 0x57a070, contact 0x465d00.
// docs/module-train.md.
#include <memory>
#include <optional>
#include <vector>

#include "assets/train.h"
#include "game/drag_lanes.h"
#include "game/road_obstacle.h"
#include "game/route.h"
#include "physics/convex_hull.h"
#include "physics/vehicle.h"

namespace nfsu {

class Train {
public:
    struct Part {
        uint32_t model = 0;  // hash of the solid
        Mat4 frame;          // place in the world
        Vec3 velocity;       // m/s
    };

    // route has to outlive the train and its copies. A copy is cheap: test drives take one along.
    Train(TrainData data, const ChunkFile& trackb, const Route& route);

    // A player's car after its step: starts the train when it is time.
    void watch(const Vehicle& car);
    void step(double dt);
    // Impulse of the hit, 0 without contact.
    float collide(Vehicle& car) const;

    bool running() const { return started_ && elapsed_ < duration(); }
    bool started() const { return started_; }
    const std::vector<Part>& parts() const { return parts_; }
    // The parts now and in the next seconds, added to out. Nothing while nobody has come near.
    void forecast(std::vector<ObstacleForecast>& out) const;

private:
    struct Track {
        TrainData data;
        std::vector<ConvexHull> hulls;  // by part
        std::vector<Vec3> sizes;        // by part: length, width, height
        DragLanes lanes;
        const Route& route;
        float crossing = 0;  // distance on the route at which a player is to meet the train
    };

    double duration() const;                                // s from the start until the last car stands
    double frame_after(size_t part, double seconds) const;  // of the way, seconds after the start
    float lead(const RouteSample& car) const;
    void place_parts(double dt);
    // start: s from now until the train starts, negative after it.
    void forecast_part(size_t part, double start, std::vector<ObstacleForecast>& out) const;

    std::shared_ptr<const Track> track_;
    std::vector<Part> parts_;
    bool started_ = false;
    double elapsed_ = 0;         // s since the start
    std::optional<float> wait_;  // s until the start at the speed of now
};

// Nothing on a track without a train.
[[nodiscard]] std::optional<Train> load_train_of_track(const std::string& data_dir, const ChunkFile& trackb,
                                                       const Route& route);

}  // namespace nfsu
