#pragma once
// What an opponent does about the other racers: Pass, Block and Draft of Speed.exe 1.4 (selector 0x44d8b0). Every
// action wishes offsets from the racing line for the nodes ahead, the path (game/opponent_path.h) turns them into
// points. docs/module-dynamics.md, "Actions of the opponents".
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

#include "game/opponent_path.h"

namespace nfsu {

enum class OpponentAction { Drive, Draft, Pass, Block };

// The opponent itself. Lateral values are m to the right of its racing line.
struct OpponentBody {
    float speed = 0;  // m/s along the road
    float accel = 0;  // m/s² along the road
    float lateral = 0;
    float half_width = 1.0f;
    float half_length = 2.3f;
};

// Another racer (record of the neighbour list, 0x57a910).
struct Neighbour {
    size_t id = 0;
    float gap = 0;  // m along the road between the centres, ahead is positive
    float speed = 0;
    float accel = 0;
    RoadBeside place;
    float half_width = 1.0f;
    float half_length = 2.3f;
    bool human = false;
    bool other_level = false;  // on a bridge above or a road below
};

struct ActionInput {
    double race_seconds = 0;
    float dt = 0;
    OpponentBody own;
    const std::vector<Neighbour>& others;
    const std::vector<PathNode>& nodes;
    bool avoiding = false;  // the action Avoid is at work, rank 300
};

class OpponentActions {
public:
    static constexpr float kNoLimit = std::numeric_limits<float>::max();

    // aggression: class 0..2 (entrant +0x736), it sets the rank of Block. Below 0: never blocks.
    explicit OpponentActions(int aggression) : aggression_(aggression) {}

    struct Order {
        std::vector<float> offsets;  // for each node, empty: the path stays as it is
        float speed_limit = kNoLimit;
    };
    Order update(const ActionInput& in);
    // Gives up what it does, returns the offsets of the way back to the line.
    std::vector<float> stop(const ActionInput& in);
    void reset();

    [[nodiscard]] OpponentAction action() const { return action_; }
    // Avoid takes over from every action with a lower rank.
    [[nodiscard]] bool gives_way_to_avoid() const;

private:
    enum class Way { Line, Left, Right };  // left or right of the target
    struct Plan {
        Way way = Way::Line;
        bool natural = false;  // the side the target leaves open
        std::vector<float> offsets;
    };
    [[nodiscard]] int block_rank() const;
    [[nodiscard]] int rank() const;
    void start(OpponentAction action, size_t target);
    void choose(const ActionInput& in);
    [[nodiscard]] const Neighbour* target(const ActionInput& in) const;
    [[nodiscard]] const Neighbour* find_block(const ActionInput& in) const;
    // Starts or renews the pass of the first car ahead that can be passed, farthest first.
    bool find_pass(const ActionInput& in);
    void end_pass(const ActionInput& in);
    [[nodiscard]] std::optional<Plan> plan(const ActionInput& in, const Neighbour& passed) const;
    Order pass(const ActionInput& in);
    Order block(const ActionInput& in) const;
    static Order draft(const ActionInput& in);

    int aggression_;
    OpponentAction action_ = OpponentAction::Drive;
    size_t target_ = 0;
    double clock_ = 0;  // s since the action started
    Way way_ = Way::Line;
};

}  // namespace nfsu
