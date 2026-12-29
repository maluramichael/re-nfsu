#pragma once
// A game session between up to kMaxPlayers games, without sockets and without a clock of its own
// (docs/module-net.md "Who computes what"). As in Speed.exe 1.4 one player hosts, the others are connected only to
// the host, and the host passes on what a player sends. Everyone drives their own car and tells the others.
//
// Received packets are untrusted: they are read with checks, their number is limited, and only packets with the
// address and the secret token of a connection reach it.
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "net/link.h"
#include "re/lobby.h"

namespace nfsu::net {

struct SessionEvent {
    enum class Kind : uint8_t {
        Connected,     // GameClient: the host has taken us, player is our own number
        Ended,         // GameClient: refused or lost, see reason. Nothing follows
        PlayerJoined,  // name
        PlayerLeft,    // reason
        Message,       // data, arrives exactly once and in order
        State,         // data, only the newest of a player
    };
    Kind kind = Kind::Message;
    uint8_t player = 0;
    EndReason reason = EndReason::Left;
    std::string name;
    std::vector<uint8_t> data;
};

// Lets only the newest state of every player through.
class NewestState {
public:
    [[nodiscard]] bool accept(uint8_t player, uint16_t sequence);
    void forget(uint8_t player) { newest_[player].reset(); }
    uint64_t lost() const { return lost_; }

private:
    std::array<std::optional<uint16_t>, kMaxPlayers> newest_;
    uint64_t lost_ = 0;
};

class GameHost {
public:
    // The transport must live longer than the session.
    GameHost(DatagramTransport& transport, HostInfo info, const std::string& player_name,
             const LinkTiming& timing = {});

    // Closed while a race runs: nobody else can join.
    void set_open(bool open) { info_.open = open; }
    const HostInfo& info() const { return info_; }  // players counts everyone in the game
    Traffic traffic() const;                        // of the players who are still there
    std::vector<Datagram> signs_of_life() const;    // one for every player, for LoadKeepAlive

    // Once per frame: reads what has arrived, sends what is due. now in seconds, never goes back.
    std::vector<SessionEvent> update(double now);
    // To everyone. Throws std::length_error above kMaxPayloadBytes.
    void send_message(const std::vector<uint8_t>& data);
    void send_state(const std::vector<uint8_t>& data);
    void close();

private:
    struct Player {
        Link link;
        uint8_t number = 0;
        uint64_t join_nonce = 0;
        std::string name;
        double joined_at = 0;
        bool confirmed = false;  // has answered with its token, so its address is real
        std::optional<EndReason> ended;
    };

    void receive(const Datagram& packet);
    void answer_stranger(const Datagram& packet, const GameHeader& header, ByteReader& reader);
    void answer_join(const NetAddress& from, uint64_t nonce, const JoinRequest& request);
    std::optional<EndReason> refusal(const JoinRequest& request) const;
    std::optional<uint8_t> free_number() const;
    void receive_from(Player& player, const GameHeader& header, ByteReader& reader);
    void confirm(Player& player);
    void remove_ended();
    static void queue(Player& player, const RosterMessage& message);
    void queue_for_others(uint8_t from, const RosterMessage& message);
    void send_state_to_others(uint8_t from, uint16_t sequence, const std::vector<uint8_t>& data);

    DatagramTransport& transport_;
    HostInfo info_;
    std::string name_;
    LinkTiming timing_;
    std::vector<Player> players_;  // without the host
    NewestState newest_;
    uint16_t state_sequence_ = 0;
    re::lobby::RateLimiter stranger_rate_;
    re::lobby::RateLimiter player_rate_;
    double now_ = 0;
    std::vector<SessionEvent> events_;
};

class GameClient {
public:
    enum class Status : uint8_t { Joining, Connected, Ended };

    // The transport must live longer than the session.
    GameClient(DatagramTransport& transport, const NetAddress& host, JoinRequest request,
               const LinkTiming& timing = {});

    Status status() const {
        if (ended_) return Status::Ended;
        return link_ ? Status::Connected : Status::Joining;
    }
    Traffic traffic() const;
    std::vector<Datagram> signs_of_life() const;  // the one for the host while connected, for LoadKeepAlive
    std::vector<SessionEvent> update(double now);
    // To everyone, only while connected. Throws std::length_error above kMaxPayloadBytes.
    void send_message(const std::vector<uint8_t>& data);
    void send_state(const std::vector<uint8_t>& data);
    void close();

private:
    void receive(const Datagram& packet);
    void receive_answer(const GameHeader& header, ByteReader& reader);
    void receive_from_host(Link& host, const GameHeader& header, ByteReader& reader);
    void receive_roster(uint8_t self, const RosterMessage& message);
    void keep_joining();
    void end(EndReason reason);

    DatagramTransport& transport_;
    NetAddress host_;
    JoinRequest request_;
    LinkTiming timing_;
    uint64_t nonce_;
    bool ended_ = false;
    std::optional<double> first_join_, last_join_;
    std::optional<Link> link_;  // while connected
    std::array<bool, kMaxPlayers> present_{};
    NewestState newest_;
    uint16_t state_sequence_ = 0;
    re::lobby::RateLimiter rate_;
    double now_ = 0;
    std::vector<SessionEvent> events_;
};

}  // namespace nfsu::net
