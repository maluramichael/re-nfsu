// The game's side of the lobby server (engine/netrace/lobby_client.h) against the real registry of the server, over a
// network in memory: list, join, introduction, and what happens without an answer or with forged ones.
#include <string>
#include <vector>

#include "check.h"
#include "fake_network.h"
#include "net/lobby.h"
#include "netrace/lobby_client.h"

using namespace nfsu;
using namespace nfsu::netrace;
using nfsu::test::check;
using nfsu::test::FakeNetwork;
using nfsu::test::FakeSocket;
using nfsu::test::kHostAddress;

namespace {

constexpr net::NetAddress kServer{0xcb007107, net::kDefaultLobbyPort};
constexpr net::NetAddress kPlayer{0xc6336409, 40000};

struct Game {
    Game(FakeNetwork& network, const net::NetAddress& address) : socket(network, address), lobby(socket) {
        lobby.set_server(kServer);
    }
    void update(double now) {
        while (const std::optional<net::Datagram> d = lobby.receive()) passed.push_back(*d);
        lobby.update(now);
    }
    FakeSocket socket;
    LobbyClient lobby;
    std::vector<net::Datagram> passed;  // what the session would get
};

struct World {
    FakeNetwork network;
    net::LobbyRegistry registry{net::LobbyConfig()};
    FakeSocket server{network, kServer};
    Game host{network, kHostAddress}, player{network, kPlayer};
    bool server_up = true;

    void run(double seconds) {
        for (const double end = network.now + seconds; network.now < end; network.now += 0.05) {
            std::vector<net::Datagram> out;
            while (const std::optional<net::Datagram> d = server.receive())
                if (server_up) registry.handle(*d, network.now, &out);
            for (const net::Datagram& d : out) server.send(d.addr, d.data);
            host.update(network.now);
            player.update(network.now);
        }
    }
};

net::SessionInfo some_game(const std::string& name) {
    net::SessionInfo info;
    info.max_players = 4;
    info.game_version = 7;
    info.name = name;
    return info;
}

}  // namespace

NFSU_TEST(lobby_client_list_and_join) {
    World w;
    w.network.delay = 0.1;
    w.network.loss = 0.1;
    w.host.lobby.offer(some_game("Boss"));
    w.player.lobby.browse(true);
    check(w.player.lobby.state() == LobbyClient::State::Asking, "asking before the first answer");
    w.run(12);
    check(w.host.lobby.listed(), "the host is listed");
    check(w.player.lobby.state() == LobbyClient::State::Online, "the server has answered");
    const std::vector<net::ListingEntry> games = w.player.lobby.games();
    check(games.size() == 1 && games[0].name == "Boss" && games[0].max_players == 4, "the player sees the game");
    if (games.empty()) return;

    w.player.lobby.join(games[0].id);
    std::optional<LobbyClient::JoinAnswer> answer;
    for (int i = 0; i < 80 && !answer; ++i) w.run(0.05), answer = w.player.lobby.take_join_answer();
    check(answer && answer->host && *answer->host == kHostAddress, "the server names the address of the host");
    w.run(3);
    check(!w.player.passed.empty() && w.player.passed[0].addr == kHostAddress && w.player.passed[0].data.size() == 1,
          "the host sends the player a packet that opens the way");

    net::SessionInfo fuller = some_game("Boss");
    fuller.players = 2;
    w.host.lobby.offer(fuller);
    w.run(10);
    check(w.player.lobby.games().size() == 1 && w.player.lobby.games()[0].players == 2, "a change replaces the entry");
    w.run(60);
    check(w.player.lobby.games().size() == 1, "the host keeps itself in the list");
    w.network.loss = 0;
    w.host.lobby.withdraw();
    w.run(5);
    check(w.player.lobby.games().empty(), "and is gone after withdrawing");
}

NFSU_TEST(lobby_client_many_pages) {
    World w;
    std::vector<net::Datagram> out;
    for (uint32_t i = 0; i < 20; ++i) {
        net::SessionInfo info = some_game("Game " + std::to_string(i));
        info.key = i + 1;
        w.registry.handle({{0x0a000001u + i, 3658}, net::encode_register(i, info)}, 0, &out);
    }
    w.player.lobby.browse(true);
    w.run(2);
    check(w.player.lobby.games().size() == 20, "all pages: " + std::to_string(w.player.lobby.games().size()));
    w.player.lobby.browse(false);
    check(w.player.lobby.games().empty(), "nothing is left after browsing");
    const size_t sent = w.network.sent;
    w.run(5);
    check(w.network.sent == sent, "and nobody asks any more");
}

NFSU_TEST(lobby_client_silent_server) {
    World w;
    w.server_up = false;
    w.player.lobby.browse(true);
    w.player.lobby.join(1);
    w.run(8);
    check(w.player.lobby.state() == LobbyClient::State::Silent, "no answer: the server is silent");
    const auto answer = w.player.lobby.take_join_answer();
    check(answer && !answer->host, "joining ends without a host");
    w.server_up = true;
    w.run(3);
    check(w.player.lobby.state() == LobbyClient::State::Online, "it is found once it is back");
    w.player.lobby.join(99);
    w.run(1);
    const auto unknown = w.player.lobby.take_join_answer();
    check(unknown && !unknown->host, "an unknown game has no host");
    w.player.lobby.set_server({});
    check(w.player.lobby.state() == LobbyClient::State::Off, "no server: off");
}

NFSU_TEST(lobby_client_forged_packets) {
    World w;
    w.server_up = false;
    w.player.lobby.browse(true);
    w.run(0.2);
    net::ListingMsg listing;
    listing.total = 1;
    listing.entries.push_back({1, 0x0a000001, 1, 1, 2, 0, 0, 0, "Trap"});
    FakeSocket stranger(w.network, {0x0a0000ff, 5000});
    for (uint32_t nonce = 0; nonce < 50; ++nonce) {
        stranger.send(kPlayer, net::encode_listing(nonce, listing));  // wrong sender
        w.server.send(kPlayer, net::encode_listing(nonce, listing));  // wrong number
    }
    std::vector<uint8_t> cut = net::encode_listing(1, listing);
    for (size_t n = 0; n < cut.size(); ++n) w.server.send(kPlayer, {cut.begin(), cut.begin() + std::ptrdiff_t(n)});
    w.server.send(kPlayer, net::encode_address_msg(net::LobbyMsg::Introduce, 0, {1, 0x0a000001, 1}));
    w.run(0.5);
    check(w.player.lobby.games().empty() && w.player.lobby.state() == LobbyClient::State::Asking,
          "forged and broken answers count for nothing");
    const std::vector<uint8_t> game_packet = net::encode_discover(5);
    stranger.send(kPlayer, game_packet);
    w.player.passed.clear();
    w.run(0.2);
    check(w.player.passed.size() == 1 && w.player.passed[0].data == game_packet, "game packets go on to the session");
}

NFSU_TEST(lobby_client_running_race) {
    World w;
    net::SessionInfo game = some_game("Boss");
    w.host.lobby.offer(game);
    w.player.lobby.browse(true);
    w.run(2);
    const auto hosts = [&] { return w.registry.sessions().size(); };
    check(w.player.lobby.games().size() == 1 && hosts() == 1 && !w.registry.sessions()[0].info.running,
          "the waiting room is listed");

    game.running = true;
    game.players = 2;
    w.host.lobby.offer(game);
    w.run(5);
    check(hosts() == 1 && w.registry.sessions()[0].info.running && w.registry.sessions()[0].info.players == 2,
          "the server knows that the race runs, and how many drive");
    check(w.player.lobby.games().empty(), "players do not see it");
    w.run(60);
    check(hosts() == 1, "the host stays registered during a long race");
    w.host.lobby.withdraw();
    w.run(1);
    check(hosts() == 0, "gone after the end");

    w.host.lobby.offer(game);
    w.run(2);
    check(hosts() == 1, "a second race");
    for (int i = 0; i < 40; ++i) w.network.now += 1, w.registry.expire(w.network.now);
    check(hosts() == 0, "gone after a lost host");
}

// A server up to 0.6.0 answers Registered without the flag and would list a running game as open.
NFSU_TEST(lobby_client_old_server) {
    World w;
    net::SessionInfo game = some_game("Boss");
    w.host.lobby.offer(game);
    w.host.update(0);
    std::optional<net::Datagram> request = w.server.receive();
    check(request.has_value(), "the host registers");
    if (!request) return;
    net::ByteReader reader(request->data.data(), request->data.size());
    net::LobbyHeader header;
    check(net::read_lobby_header(reader, &header), "with a readable request");
    net::RegisteredMsg old_answer;
    old_answer.id = 1;
    w.server.send(kHostAddress, net::encode_registered(header.nonce, old_answer));
    w.host.update(0.1);
    check(w.host.lobby.listed(), "the old server lists the waiting room");
    while (w.server.receive()) {
    }
    game.running = true;
    w.host.lobby.offer(game);
    w.host.update(0.2);
    request = w.server.receive();
    check(request && net::LobbyMsg(request->data[6]) == net::LobbyMsg::Unregister && !w.host.lobby.listed(),
          "at the start the host leaves the old server");
    w.host.update(30);
    check(!w.server.receive(), "and stays away");
}
