// Connection between games (engine/net/session.h, lan_search.h): joining, messages over a bad line, leaving, a lost
// partner, broken and forged packets. In memory with a clock of its own, and once with two real processes.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "fake_network.h"
#include "net/lan_search.h"
#include "net/load_keep_alive.h"
#include "net/session.h"
#include "platform/udp_socket.h"

using namespace nfsu;
using namespace nfsu::net;
using nfsu::test::check;
using nfsu::test::FakeNetwork;
using nfsu::test::FakeSocket;
using nfsu::test::kHostAddress;
using Kind = SessionEvent::Kind;

namespace {

constexpr uint32_t kGameVersion = 7;
constexpr double kFrame = 0.02;

std::vector<uint8_t> bytes(const std::string& text) {
    return {text.begin(), text.end()};
}

HostInfo host_info(uint8_t max_players = kMaxPlayers) {
    HostInfo info;
    info.name = "Night race";
    info.max_players = max_players;
    info.game_version = kGameVersion;
    return info;
}

struct Guest {
    Guest(FakeNetwork& network, uint8_t number, uint32_t game_version = kGameVersion)
        : address{0xc6336401u + number, 40000},
          socket(network, address),
          client(socket, kHostAddress, {game_version, "Guest" + std::to_string(number)}) {}

    bool ended_with(EndReason reason) const {
        return client.status() == GameClient::Status::Ended && !events.empty() && events.back().kind == Kind::Ended &&
               events.back().reason == reason;
    }

    NetAddress address;
    FakeSocket socket;
    GameClient client;
    std::vector<SessionEvent> events;
};

struct Party {
    explicit Party(uint8_t max_players = kMaxPlayers) : host(socket, host_info(max_players), "Boss") {}

    Guest& add(uint32_t game_version = kGameVersion) {
        guests.push_back(std::make_unique<Guest>(network, uint8_t(guests.size() + 1), game_version));
        return *guests.back();
    }
    void run(double seconds) {
        for (const double end = network.now + seconds; network.now < end; network.now += kFrame) {
            for (SessionEvent& e : host.update(network.now)) events.push_back(std::move(e));
            for (const auto& g : guests)
                for (SessionEvent& e : g->client.update(network.now)) g->events.push_back(std::move(e));
        }
    }

    FakeNetwork network;
    FakeSocket socket{network, kHostAddress};
    GameHost host;
    std::vector<SessionEvent> events;  // of the host
    std::vector<std::unique_ptr<Guest>> guests;
};

std::vector<SessionEvent> of_kind(const std::vector<SessionEvent>& events, Kind kind) {
    std::vector<SessionEvent> out;
    std::copy_if(events.begin(), events.end(), std::back_inserter(out),
                 [&](const SessionEvent& e) { return e.kind == kind; });
    return out;
}

// All messages of a player in the order they arrived, joined with commas.
std::string messages_from(const std::vector<SessionEvent>& events, uint8_t player) {
    std::string out;
    for (const SessionEvent& e : events)
        if (e.kind == Kind::Message && e.player == player) out += std::string(e.data.begin(), e.data.end()) + ",";
    return out;
}

bool states_only_rise(const std::vector<SessionEvent>& events, uint8_t player) {
    int last = -1;
    for (const SessionEvent& e : events) {
        if (e.kind != Kind::State || e.player != player) continue;
        if (e.data.size() != 1 || int(e.data[0]) <= last) return false;
        last = e.data[0];
    }
    return last >= 0;
}

double real_seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Runs the host with the real clock until the event comes. false after ten seconds. Other events stay in inbox for a
// later call: a slow run gets a state and the answer from the same update.
bool wait_for(GameHost& host, std::vector<SessionEvent>& inbox, Kind kind, SessionEvent* found) {
    for (const double end = real_seconds() + 10; real_seconds() < end;) {
        for (SessionEvent& e : host.update(real_seconds())) inbox.push_back(std::move(e));
        const auto it = std::find_if(inbox.begin(), inbox.end(), [&](const SessionEvent& e) { return e.kind == kind; });
        if (it != inbox.end()) {
            *found = std::move(*it);
            inbox.erase(it);
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

#ifdef _WIN32
FILE* open_pipe(const std::string& command) {
    return _popen(command.c_str(), "r");
}
int close_pipe(FILE* pipe) {
    return _pclose(pipe);
}
#else
FILE* open_pipe(const std::string& command) {
    return popen(command.c_str(), "r");
}
int close_pipe(FILE* pipe) {
    return pclose(pipe);
}
#endif

}  // namespace

NFSU_TEST(net_addresses) {
    const auto plain = parse_address("192.0.2.16", 3658);
    const auto with_port = parse_address("198.51.100.7:4000", 3658);
    check(plain && address_string(*plain) == "192.0.2.16:3658", "an address without a port gets the default one");
    check(with_port && address_string(*with_port) == "198.51.100.7:4000", "an address with a port");
    for (const char* bad : {"", "1.2.3", "1.2.3.4.5", "256.1.1.1", "1.2.3.4:", "1.2.3.4:70000", "1.2.3.4:0", "0.0.0.0",
                            "a.b.c.d", " 1.2.3.4", "1.2.3.4 ", "-1.2.3.4", "1..2.3"})
        check(!parse_address(bad, 3658), std::string("no address: \"") + bad + "\"");
}

NFSU_TEST(net_join_and_leave) {
    Party party;
    Guest& a = party.add();
    Guest& b = party.add();
    party.run(1);
    check(party.host.info().players == 3, "two players have joined the host");
    const auto connected = of_kind(a.events, Kind::Connected);
    check(connected.size() == 1 && connected[0].player == 1, "the first one is player 1");
    const auto seen = of_kind(b.events, Kind::PlayerJoined);
    check(seen.size() == 2, "the second one sees the host and the first one");
    check(std::any_of(seen.begin(), seen.end(), [](const auto& e) { return e.player == 0 && e.name == "Boss"; }),
          "with the name of the host");
    a.client.send_message(bytes("hello"));
    b.client.close();
    party.run(1);
    check(messages_from(party.events, 1) == "hello,", "the message reaches the host");
    const auto left = of_kind(a.events, Kind::PlayerLeft);
    check(left.size() == 1 && left[0].player == 2 && left[0].reason == EndReason::Left, "the others see who leaves");
    check(party.host.info().players == 2, "and the host counts one less");
    party.host.close();
    party.run(0.5);
    check(a.ended_with(EndReason::HostClosed), "the host closes the game");
}

NFSU_TEST(net_refusals) {
    Party party(2);
    const Guest& wrong = party.add(kGameVersion + 1);
    Guest& first = party.add();
    party.run(0.5);
    const Guest& second = party.add();
    party.run(0.5);
    check(wrong.ended_with(EndReason::GameVersion), "another version of the game is refused");
    check(first.client.status() == GameClient::Status::Connected, "the first one joins");
    check(second.ended_with(EndReason::Full), "a full game refuses the next one");
    first.client.close();
    party.run(0.5);
    party.host.set_open(false);
    const Guest& late = party.add();
    party.run(0.5);
    check(late.ended_with(EndReason::Closed), "nobody joins a running race");

    // A game with another protocol: the version is at offset 4 of the header.
    FakeSocket old(party.network, {0xc6336463, 1});
    std::vector<uint8_t> join = encode_join(99, {kGameVersion, "Old"});
    join[4] = 0xee;
    old.send(kHostAddress, join);
    party.run(0.1);
    const auto answer = old.receive();
    ByteReader reader(answer ? answer->data.data() : nullptr, answer ? answer->data.size() : 0);
    const auto header = read_game_header(reader);
    check(header && header->type == GameMsg::Refused && read_end_reason(reader) == EndReason::ProtocolVersion,
          "another protocol version gets an answer");

    FakeNetwork empty;
    Guest alone(empty, 1);
    for (; empty.now < 11; empty.now += kFrame)
        for (SessionEvent& e : alone.client.update(empty.now)) alone.events.push_back(std::move(e));
    check(alone.ended_with(EndReason::NoAnswer), "no host: gives up after ten seconds");
}

NFSU_TEST(net_bad_line) {
    Party party;
    party.network.loss = 0.2;
    party.network.delay = 0.05;
    party.network.jitter = 0.08;
    party.network.doubled = 0.1;
    Guest& a = party.add();
    const Guest& b = party.add();
    party.run(4);
    check(party.host.info().players == 3, "both join in spite of 20 % loss");
    const auto connected = of_kind(a.events, Kind::Connected);
    if (connected.empty()) return;
    const uint8_t player = connected[0].player;  // on a bad line the second guest can be faster
    std::string wanted;
    for (int i = 0; i < 100; ++i) {
        const std::string text = std::to_string(i);
        wanted += text + ",";
        a.client.send_message(bytes(text));
        party.host.send_message(bytes(text));
        a.client.send_state({uint8_t(i)});
        party.run(0.1);
    }
    party.run(5);
    check(messages_from(party.events, player) == wanted, "every message reaches the host once and in order");
    check(messages_from(b.events, player) == wanted, "and the other player through the host");
    check(messages_from(b.events, 0) == wanted, "the same for messages of the host");
    check(states_only_rise(party.events, player) && states_only_rise(b.events, player),
          "an old state never follows a newer one");
}

NFSU_TEST(net_sequence_wraps) {
    NewestState newest;
    check(newest.accept(1, 65534) && newest.accept(1, 65535) && newest.accept(1, 0) && newest.accept(1, 1),
          "states go on after 65535");
    check(!newest.accept(1, 65535) && !newest.accept(1, 1), "old and repeated ones are dropped");
    check(newest.accept(2, 5), "every player counts alone");

    FakeNetwork network;
    FakeSocket left(network, {1, 1}), right(network, {2, 2});
    Link sender({{2, 2}, 9, 0}, {}, 0), receiver({{1, 1}, 9, 1}, {}, 0);
    size_t delivered = 0;
    for (int i = 0; i < 70000; ++i, network.now += kFrame) {
        if (!sender.queue({})) break;
        sender.send_due(left, network.now);
        while (const auto packet = right.receive()) {
            ByteReader reader(packet->data.data(), packet->data.size());
            const auto header = read_game_header(reader);
            const auto link = read_link_header(reader);
            if (!header || !link) continue;
            receiver.received(*link, network.now);
            if (header->type == GameMsg::Reliable) delivered += receiver.accept_reliable(link->sequence, {}).size();
        }
        receiver.send_due(right, network.now);
        while (const auto packet = left.receive()) {
            ByteReader reader(packet->data.data(), packet->data.size());
            if (!read_game_header(reader)) continue;
            if (const auto link = read_link_header(reader)) sender.received(*link, network.now);
        }
    }
    check(delivered == 70000, "messages too: " + std::to_string(delivered));
}

NFSU_TEST(net_lost_partner) {
    Party party;
    Guest& a = party.add();
    const Guest& b = party.add();
    party.run(1);
    party.run(30);
    check(party.host.info().players == 3, "a silent but living connection stays");
    a.socket.muted = true;  // hears nothing any more, and its own packets stop after its timeout
    party.run(19);
    check(a.client.status() == GameClient::Status::Connected, "19 seconds of silence are not enough");
    party.run(2);
    check(a.ended_with(EndReason::TimedOut), "after 20 seconds the player notices");
    party.run(21);
    const auto left = of_kind(b.events, Kind::PlayerLeft);
    check(left.size() == 1 && left[0].player == 1 && left[0].reason == EndReason::TimedOut,
          "the host notices too and tells the others");
    check(b.client.status() == GameClient::Status::Connected, "who stay connected");
}

NFSU_TEST(net_broken_packets) {
    Party party;
    Guest& a = party.add();
    party.run(1);
    a.client.send_message(bytes("before"));
    party.run(0.5);
    const std::vector<uint8_t> real = a.socket.last;  // carries the real token
    party.events.clear();
    a.events.clear();
    FakeSocket stranger(party.network, {0xc63364c8, 5});
    const auto random_byte = [&] { return uint8_t(party.network.random() * 256); };
    for (int i = 0; i < 20000; ++i) {
        std::vector<uint8_t> packet(size_t(party.network.random() * 1400));
        std::generate(packet.begin(), packet.end(), random_byte);
        if (i % 2 == 0) {  // a real header with garbage behind it
            packet.resize((std::max)(packet.size(), kGameHeaderBytes));
            std::copy_n(real.begin(), kGameHeaderBytes, packet.begin());
            packet[6] = uint8_t(i / 2 % 9);  // the type; Leave would really end the connection
            packet[7] = uint8_t(i / 18 % 5);
        }
        // Garbage from a stranger, and from the addresses of host and player.
        stranger.send(i % 3 == 0 ? a.address : kHostAddress, packet);
        party.network.put(kHostAddress, a.address, packet);
        if (i % 50 == 0) party.run(kFrame);
    }
    party.run(5);
    check(party.host.info().players == 2 && a.client.status() == GameClient::Status::Connected,
          "20000 broken packets do not end the connection");
    check(of_kind(party.events, Kind::State).empty() && of_kind(party.events, Kind::Message).empty(),
          "and a stranger with the token but another address reaches nobody");
    a.client.send_message(bytes("after"));
    party.run(1);
    check(messages_from(party.events, 1) == "after,", "messages go on");
}

NFSU_TEST(net_forged_and_flooding) {
    Party party;
    Guest& a = party.add();
    const Guest& b = party.add();
    party.run(1);
    // Player 1 claims to be player 2: number at offset 7 of the header.
    a.client.send_state({1});
    std::vector<uint8_t> forged = a.socket.last;
    forged[7] = 2;
    party.events.clear();
    party.network.put(a.address, kHostAddress, forged);
    party.run(0.1);
    check(of_kind(party.events, Kind::State).size() == 1, "a player cannot speak for another one");

    FakeSocket flood(party.network, {0xc63364c8, 5});
    const size_t before = party.network.sent;
    for (int i = 0; i < 1000; ++i) flood.send(kHostAddress, encode_discover(uint64_t(i)));
    party.run(1);
    check(party.network.sent - before < 1000 + 60, "a stranger gets a few answers per second at most");
    check(flood.last.size() >= encode_offer(1, party.host.info()).size(), "no answer is longer than its question");

    for (int i = 0; i < 1000; ++i) a.client.send_state({2});
    party.events.clear();
    party.run(1);
    check(of_kind(party.events, Kind::State).size() < 400, "a flooding player is limited");
    check(b.client.status() == GameClient::Status::Connected, "the others play on");

    // Joins that never answer the welcome hold the last slot only for a while.
    FakeSocket ghost(party.network, {0xc63364c9, 6});
    ghost.send(kHostAddress, encode_join(5, {kGameVersion, "Ghost"}));
    party.run(1);
    check(party.host.info().players == 3, "a player who never answers does not count");
    party.run(5);
    const Guest& real = party.add();
    party.run(1);
    check(real.client.status() == GameClient::Status::Connected, "and its slot is free again");
}

// 0.6.0 is out: its Discover is zeros after the header, and it refuses an Offer with anything after the name.
NFSU_TEST(net_version_text_old_and_new) {
    Party party;
    HostInfo info = host_info();
    info.version = "0.7.0";
    constexpr bool kOldQuestion = false;  // a Discover that does not ask for the version
    std::vector<uint8_t> old_offer = encode_offer(3, info, kOldQuestion);
    ByteReader old(old_offer.data() + kGameHeaderBytes, old_offer.size() - kGameHeaderBytes);
    const std::optional<HostInfo> from_old = read_host_info(old);
    check(from_old && from_old->version.empty() && from_old->name == info.name, "a host without the text is read");
    const std::vector<uint8_t> offer = encode_offer(3, info);
    check(std::equal(old_offer.begin(), old_offer.end(), offer.begin()) && offer.size() == old_offer.size() + 6,
          "the text comes after what 0.6.0 knows");
    check(offer.size() <= kStrangerPacketBytes, "no longer than the question");

    info.name = "Boss";
    constexpr NetAddress kOther{0xc6336430, 1};
    FakeSocket socket(party.network, kOther);
    GameHost host(socket, info, "Boss");
    FakeSocket asker(party.network, {0xc6336431, 2});
    std::vector<uint8_t> discover = encode_discover(3);
    ByteReader asked(discover.data() + kGameHeaderBytes, discover.size() - kGameHeaderBytes);
    check(read_discover_wants_version(asked), "a new game asks for the text");
    discover[kGameHeaderBytes] = 0;  // as 0.6.0 sends it
    asker.send(kOther, discover);
    party.network.now += 0.1;
    host.update(party.network.now);
    party.network.now += 0.1;
    const std::optional<Datagram> answer = asker.receive();
    check(answer && answer->data == encode_offer(3, host.info(), kOldQuestion), "an old game gets the old answer");
}

NFSU_TEST(net_lan_search) {
    Party party;
    FakeSocket socket(party.network, {0xc6336432, 7});
    LanSearch search(socket, kHostAddress);
    search.update(party.network.now);
    party.run(0.1);
    const auto& hosts = search.update(party.network.now);
    check(hosts.size() == 1 && hosts[0].address == kHostAddress, "the host answers");
    check(!hosts.empty() && hosts[0].info.name == "Night race" && hosts[0].info.players == 1 && hosts[0].info.open,
          "with its name and players");
    party.network.put({0xc6336433, 8}, {0xc6336432, 7}, encode_offer(1, host_info()));
    check(search.update(party.network.now).size() == 1, "an answer to a question nobody asked is dropped");
    check(search.update(party.network.now + 10).empty(), "a host that is gone leaves the list");
}

// One side loads for longer than the timeout and does not call update(). The other one does all the time.
NFSU_TEST(net_long_load) {
    LinkTiming timing;
    timing.timeout = 1;  // so that the test does not wait 20 seconds
    timing.keep_alive = 0.1;
    constexpr double kLoad = 2.5;
    UdpSocket host_socket({0x7f000001, 0}), guest_socket({0x7f000001, 0});
    GameHost host(host_socket, host_info(), "Boss", timing);
    GameClient guest(guest_socket, {0x7f000001, host_socket.port()}, {kGameVersion, "Guest"}, timing);
    const auto run = [](double seconds, const auto& update) {
        for (const double end = real_seconds() + seconds; real_seconds() < end;) {
            update();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    const auto update_host = [&] { host.update(real_seconds()); };
    const auto update_guest = [&] { guest.update(real_seconds()); };
    const auto connected = [&] { return host.info().players == 2 && guest.status() == GameClient::Status::Connected; };
    const auto update_both = [&] { update_host(), update_guest(); };
    run(0.5, update_both);
    check(connected(), "the guest joins");
    {
        const LoadKeepAlive alive(guest_socket, guest.signs_of_life(), timing.keep_alive);
        run(kLoad, update_host);
    }
    run(0.2, update_both);
    check(connected(), "the host keeps a guest who loads");
    {
        const LoadKeepAlive alive(host_socket, host.signs_of_life(), timing.keep_alive);
        run(kLoad, update_guest);
    }
    run(0.2, update_both);
    check(connected(), "and the guest a host who loads");
    run(kLoad, update_host);
    check(host.info().players == 1, "without a sign of life the guest is gone");
}

NFSU_TEST(net_two_processes) {
    UdpSocket socket({0x7f000001, 0});
    LinkTiming timing;
    timing.timeout = 1;  // so that the test does not wait 20 seconds; the peer sends 50 states per second
    HostInfo info = host_info();
    info.game_version = 1;
    GameHost host(socket, info, "Boss", timing);
    for (const std::string farewell : {"leave", "vanish"}) {
        FILE* const pipe = open_pipe(std::string("\"") + NFSU_NET_PEER_EXE + "\" " + std::to_string(socket.port()));
        check(pipe != nullptr, "the second process starts");
        if (!pipe) return;
        std::vector<SessionEvent> inbox;  // of this peer only
        SessionEvent event;
        const bool joined = wait_for(host, inbox, Kind::PlayerJoined, &event);
        check(joined && event.name == "Peer", "it joins");
        host.send_message(bytes("ping"));
        check(wait_for(host, inbox, Kind::State, &event) && event.data == std::vector<uint8_t>{42},
              "its state arrives");
        check(wait_for(host, inbox, Kind::Message, &event) && event.data == bytes("answer to ping"), "it answers");
        host.send_message(bytes(farewell));
        const EndReason wanted = farewell == "leave" ? EndReason::Left : EndReason::TimedOut;
        check(wait_for(host, inbox, Kind::PlayerLeft, &event) && event.reason == wanted,
              farewell == "leave" ? "it leaves" : "it vanishes, the host notices");
        check(close_pipe(pipe) == 0, "the second process ended well");
    }
    bool taken = false;
    try {
        const UdpSocket second({0x7f000001, socket.port()});
    } catch (const std::runtime_error&) {
        taken = true;
    }
    check(taken, "a port that is taken is reported");
}
