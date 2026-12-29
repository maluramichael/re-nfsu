#pragma once
// A race between games: the connection, which outlives the change from waiting to racing. It comes from the command
// line
// (-net-host, -net-join, with a mode that waits for the other players) or from PLAY ONLINE (online_play.h). The rules
// are in engine/netrace.
#include <memory>
#include <optional>
#include <string>

#include "mode.h"
#include "net/load_keep_alive.h"
#include "net_line.h"
#include "netrace/match_log.h"
#include "netrace/net_race.h"
#include "re/match_sender.h"

namespace nfsu::app {

// What one game brings along.
struct NetSetup {
    std::string name;
    netrace::CarDescription car;
    std::optional<net::NetAddress> host;  // empty: this game hosts
    // Only for the host:
    netrace::RacePlan plan;
    uint8_t mode = 0;  // QuickRaceMode, for the lists
    int max_players = net::kMaxPlayers;
    int start_with = 0;                    // starts by itself with so many players, 0: with start()
    std::optional<net::NetAddress> lobby;  // server that shows the game
    bool from_menu = false;                // goes back to PLAY ONLINE after the race
    re::match::When report;                // may the host send the anonymous match report
};

// Games of different versions do not play together: they compute the cars differently.
uint32_t net_game_version();
// Name and online reputation of the player for the others.
std::string net_player_name(const Context& ctx);
int net_reputation(const Context& ctx);
// The consent to the match report, and whether this run plays without a player.
re::match::When match_report_when(const Context& ctx);
// The menu after a race: PLAY ONLINE if the race came from there.
ModeRequest menu_after_race(const Context& ctx);
// Setup and line of -net-host and -net-join. Throws std::runtime_error if the address is none.
NetSetup net_setup_from(const Context& ctx);
std::shared_ptr<NetLine> open_net_line(const Options& opt, uint16_t port);

class NetPlay {
public:
    NetPlay(NetSetup setup, std::shared_ptr<NetLine> line);
    NetPlay(const NetPlay&) = delete;
    NetPlay& operator=(const NetPlay&) = delete;
    NetPlay(NetPlay&&) = delete;
    NetPlay& operator=(NetPlay&&) = delete;
    // Says goodbye. A host waits a moment for players who do not have the result yet.
    ~NetPlay();

    // Every frame, whatever the game does. now: real seconds.
    void update(double now);
    // While it exists, the others hear from this game without update(). For the time a race loads.
    [[nodiscard]] std::unique_ptr<net::LoadKeepAlive> keep_alive_while_loading();
    netrace::NetGame& game() { return game_; }
    const netrace::NetGame& game() const { return game_; }
    const std::string& own_name() const { return setup_.name; }
    bool complete() const { return table_.complete; }  // the result is final
    bool from_menu() const { return setup_.from_menu; }
    std::string status() const;  // for the title of the window while waiting

    // Host: the address of the lobby server, if it was not known yet at the start. Only the first one counts.
    void set_lobby(const net::NetAddress& server);
    // Host: another track or number of laps, everybody who waits sees it.
    void change_plan(const netrace::RacePlan& plan);
    // Host: false while there are not enough players.
    bool start();
    // The race as the host has announced it, empty before that.
    std::optional<ModeRequest> race_request() const;

    // The description of the car racer k of the simulation drives.
    const netrace::CarDescription& car_of_racer(size_t k) const;
    // The places so far, the same text in every game.
    std::string result_text(const netrace::RaceTable& table) const;
    void show_table(const netrace::RaceTable& table);
    // Own online reputation after the race as the places are now (game/online_reputation.h).
    int reputation_after(int laps) const;

private:
    void announce_when_full();
    void show_in_lobby();
    // Host: once per race, to the lobby server of the game. complete: the result is final.
    void send_report(bool complete);

    NetSetup setup_;
    std::shared_ptr<NetLine> line_;
    netrace::NetGame game_;
    netrace::MatchLog match_;
    re::match::Sender report_;
    double now_ = 0;
    netrace::RaceTable table_;
    size_t players_logged_ = 0;
    size_t players_in_lobby_ = 0;  // as the server knows it, 0: not shown
    bool running_in_lobby_ = false;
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
