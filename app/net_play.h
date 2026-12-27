#pragma once
// A race between games from the command line (-net-host, -net-join): the connection, which outlives the change from
// waiting to racing, and the mode that waits for the other players. The rules are in engine/netrace. The menu for it
// is a card of its own (PLAY ONLINE).
#include <memory>
#include <optional>
#include <string>

#include "mode.h"
#include "netrace/bad_line.h"
#include "netrace/net_race.h"
#include "platform/udp_socket.h"

namespace nfsu::app {

class NetPlay {
public:
    // Throws std::runtime_error if the port is taken or the address is none.
    NetPlay(const Options& opt, const std::string& player_name);
    NetPlay(const NetPlay&) = delete;
    NetPlay& operator=(const NetPlay&) = delete;
    NetPlay(NetPlay&&) = delete;
    NetPlay& operator=(NetPlay&&) = delete;
    // Says goodbye. A host waits a moment for players who do not have the result yet.
    ~NetPlay();

    // Every frame, whatever the game does. now: real seconds, also while loading.
    void update(double now);
    netrace::NetGame& game() { return game_; }
    const std::string& own_name() const { return name_; }
    std::string status() const;  // for the title of the window while waiting

    // The description of the car racer k of the simulation drives.
    const netrace::CarDescription& car_of_racer(size_t k) const;
    // The places so far, the same text in every game.
    std::string result_text(const netrace::RaceTable& table) const;
    void show_table(const netrace::RaceTable& table);

private:
    void announce_when_full();

    const Options& options_;
    std::string name_;
    UdpSocket socket_;
    netrace::BadLine line_;
    netrace::NetGame game_;
    double now_ = 0;
    bool complete_ = false;
};

// Shows nothing but the title of the window, until the host announces the race.
class NetWaitMode final : public Mode {
public:
    explicit NetWaitMode(Context& ctx);
    const char* name() const override { return "net"; }
    void update(float dt) override;
    void draw() override {}

private:
    Context& ctx_;
    std::string shown_;
};

bool net_play_wanted(const Options& opt);

}  // namespace nfsu::app
