#pragma once
// One end of a connection between two games: numbers the packets, repeats reliable messages until the other side has
// confirmed them, keeps the connection alive and notices when the other side is gone. Used by the host for every
// player and by a player for the host (net/session.h).
//
// Reliable messages are confirmed up to the newest one without a gap. One that arrives before its predecessor waits
// here: without that a line with changing delay carries only a few messages per second (test net_bad_line).
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "net/game_protocol.h"
#include "net/transport.h"

namespace nfsu::net {

// Seconds.
struct LinkTiming {
    double keep_alive = 1;  // at least one packet in this time, Speed.exe 1.4, 0x6b6328 and 0x6b631c
    double timeout = 20;    // without a packet the other side is lost, Speed.exe 1.4, 0x6b632c and 0x6b6320
    double resend = 0.2;    // an unconfirmed message goes out again, our value
};

// Totals of one or more links since they exist.
struct Traffic {
    uint64_t sent = 0, received = 0;
    uint64_t lost = 0;  // states that never came: gaps in their numbers (NewestState)
};

class Link {
public:
    struct Identity {
        NetAddress remote;
        uint64_t token = 0;
        uint8_t player = 0;  // our own number
    };
    Link(const Identity& identity, const LinkTiming& timing, double now);

    const Identity& identity() const { return identity_; }

    // false: too many messages wait for a confirmation, the connection is of no use any more.
    [[nodiscard]] bool queue(const RosterMessage& message);
    void add_to(Traffic& total) const { total.sent += sent_, total.received += received_; }
    void send_state(DatagramTransport& transport, uint8_t player, uint16_t sequence, const std::vector<uint8_t>& data);
    void send_leave(DatagramTransport& transport, EndReason reason);
    // New and repeated messages, confirmations and signs of life.
    void send_due(DatagramTransport& transport, double now);

    // The packet send_due sends when there is nothing else, for LoadKeepAlive.
    Datagram sign_of_life() const;

    // Counts a packet of the other side.
    void received(const LinkHeader& link, double now);
    // Takes a reliable message and returns those that are next in order now, none if one before it is still missing.
    [[nodiscard]] std::vector<RosterMessage> accept_reliable(uint16_t sequence, RosterMessage message);
    bool timed_out(double now) const { return now - last_received_ > timing_.timeout; }

private:
    struct Pending {
        uint16_t sequence = 0;
        std::vector<uint8_t> body;
        std::optional<double> sent_at;
    };

    void send(DatagramTransport& transport, const GameHeader& header, uint16_t sequence,
              const std::vector<uint8_t>& body);
    void send_own(DatagramTransport& transport, GameMsg type, uint16_t sequence, const std::vector<uint8_t>& body);

    Identity identity_;
    LinkTiming timing_;
    std::deque<Pending> pending_;
    uint16_t next_sequence_ = 1;
    uint16_t last_accepted_ = 0;
    std::map<uint16_t, RosterMessage> early_;  // at most kMaxPending
    bool confirmation_due_ = true;             // the first packet tells the host that the player has its token
    bool sent_since_check_ = false;
    double last_sent_;
    double last_received_;
    uint64_t sent_ = 0, received_ = 0;
};

}  // namespace nfsu::net
