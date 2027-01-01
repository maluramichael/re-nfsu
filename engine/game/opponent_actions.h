#pragma once
// What an opponent does about the other cars and after a hit, the actions of Speed.exe 1.4 (selector 0x44d8b0). Every
// action wishes offsets from the racing line for the nodes ahead, the path (game/opponent_path.h) turns them into
// points. docs/module-dynamics/opponents.md, "Actions of the opponents".
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "game/opponent_unstuck.h"
#include "game/opponent_ways.h"

namespace nfsu {

enum class OpponentAction { Drive, Draft, Pass, Block, Avoid, JustGotHit, AvoidCross, Accident, GetUnstuck };

class OpponentActions {
public:
    static constexpr float kNoLimit = std::numeric_limits<float>::max();

    struct Character {
        int aggression = -1;     // class 0..2 (entrant +0x736), it sets the rank of Block. Below 0: never blocks.
        float attention = 1.0f;  // chance to notice a car it could avoid or pass
        uint32_t seed = 1;
    };
    explicit OpponentActions(const Character& who) : who_(who), random_(who.seed) {}

    struct Order {
        std::vector<float> offsets;  // for each node, empty: the path stays as it is
        float speed_limit = kNoLimit;
        std::optional<float> speed;  // m/s, instead of the speed of the road, negative: backwards
        bool nitrous = false;        // wants a shot now
    };
    Order update(const ActionInput& in);
    void reset();

    [[nodiscard]] OpponentAction action() const { return action_; }
    // It lay on its side for too long.
    [[nodiscard]] bool wants_reset() const { return gave_up_; }

private:
    [[nodiscard]] int block_rank() const;
    [[nodiscard]] int rank() const;
    void start(OpponentAction action, size_t target);
    void choose(const ActionInput& in);
    // Back to Drive when the reason of the action is gone.
    void end_action(const ActionInput& in);
    bool react(const ActionInput& in);  // starts JustGotHit or AvoidCross
    [[nodiscard]] std::optional<Contact> contact_ahead(const ActionInput& in) const;
    bool start_unstuck(const ActionInput& in);
    // Meets the crossing car again. False: the side street is passed.
    bool follow_crossing(const ActionInput& in);
    [[nodiscard]] const Neighbour* target(const ActionInput& in) const;
    [[nodiscard]] const Neighbour* find_block(const ActionInput& in) const;
    // The car that Avoid has to look after: the first one on the way of now, or the one it is already going past.
    [[nodiscard]] std::optional<size_t> find_avoid(const ActionInput& in) const;
    bool start_avoid(const ActionInput& in);
    [[nodiscard]] bool notices(const ActionInput& in, size_t car);
    std::vector<float> take(const ActionInput& in, PlannedWay way);
    // Starts or renews the pass of the first car ahead that can be passed, farthest first.
    bool find_pass(const ActionInput& in);
    void end_pass(const ActionInput& in);
    [[nodiscard]] std::optional<PlannedWay> plan(const ActionInput& in, const Neighbour& passed) const;
    Order pass(const ActionInput& in);
    Order block(const ActionInput& in);
    Order avoid(const ActionInput& in);
    Order after_hit(const ActionInput& in);
    Order at_crossing(const ActionInput& in);
    PlannedWay go_round(const ActionInput& in, const Neighbour* threat);
    std::vector<float> keep_lane(const ActionInput& in);
    static Order draft(const ActionInput& in);

    Character who_;
    uint32_t random_;
    OpponentAction action_ = OpponentAction::Drive;
    size_t target_ = 0;
    double clock_ = 0;          // s since the action started
    double avoid_seconds_ = 0;  // how long this Avoid lasts
    float street_end_ = 0;      // AvoidCross: m ahead to the far edge of the side street
    int meet_step_ = 0;         // AvoidCross: of the plan, when the two would meet
    bool gave_up_ = false;
    LongRest rest_;
    double reverse_seconds_ = 0;        // GetUnstuck: at least
    std::optional<double> unstuck_at_;  // race time of its last start
    Lane lane_;
    std::optional<size_t> claimed_;
    std::optional<size_t> overlooked_;  // the car it did not notice
    double overlooked_at_ = 0;          // race time
};

}  // namespace nfsu
