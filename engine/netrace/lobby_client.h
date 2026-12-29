#pragma once
// The game's side of the lobby server (net/lobby_protocol.h, docs/module-net.md "Lobby server"): asks for the list of
// games, reports the own one, and lets the server introduce two games to each other.
//
// It sits between the socket and the session, because both have to use the same port: the address the server sees is
// the one the other game reaches. Packets of the server stay here, everything else goes on to the session.
#include <optional>
#include <string>
#include <vector>

#include "net/lobby_protocol.h"
#include "net/transport.h"

namespace nfsu::netrace {

class LobbyClient final : public net::DatagramTransport {
public:
    enum class State {
        Off,     // no server is set
        Asking,  // no answer yet
        Online,
        Silent,  // it does not answer, we keep asking
    };

    // line must live longer.
    explicit LobbyClient(net::DatagramTransport& line) : line_(line) {}

    void set_server(const net::NetAddress& server);
    State state() const { return state_; }

    // Player: keeps the list fresh while it is on.
    void browse(bool on);
    const std::vector<net::ListingEntry>& games() const { return games_; }
    // Player: asks where the host of a game is. The server tells the host about us at the same time.
    void join(uint32_t id);
    struct JoinAnswer {
        std::optional<net::NetAddress> host;  // empty: the game is gone or the server is silent
    };
    std::optional<JoinAnswer> take_join_answer();

    // Host: shows the game in the list until withdraw(). Call it again when something has changed.
    // A running game is withdrawn instead, if the server would list it to players.
    void offer(net::SessionInfo game);
    void withdraw();
    bool listed() const { return listed_id_.has_value(); }

    // Once per frame, now in seconds. Reads nothing: that happens in receive().
    void update(double now);

    void send(const net::NetAddress& to, const std::vector<uint8_t>& data) override { line_.send(to, data); }
    [[nodiscard]] std::optional<net::Datagram> receive() override;

private:
    struct Question {
        uint32_t nonce = 0;
        double asked = 0;
        int tries = 0;
    };
    // A player who is about to connect: a few packets to him open the way through our router.
    struct Introduced {
        net::NetAddress player;
        int left = 0;
        double next = 0;
    };

    void handle(const net::Datagram& packet);
    void answered();
    void take_page(net::ByteReader& reader);
    void take_host(net::ByteReader& reader);
    void introduce(net::ByteReader& reader);
    void ask_for_page();
    void ask_for_host();
    void report_game();
    void open_ways();
    // The question if it is due: never asked, or without an answer for too long. Counts the try. Otherwise nullptr.
    const Question* due(std::optional<Question>& question);

    net::DatagramTransport& line_;
    net::NetAddress server_;
    State state_ = State::Off;
    double now_ = 0;

    bool browsing_ = false;
    std::optional<Question> page_question_;
    double next_list_ = 0;
    uint16_t page_ = 0;
    std::vector<net::ListingEntry> gathering_, games_;

    std::optional<uint32_t> wanted_;
    std::optional<Question> join_question_;
    std::optional<JoinAnswer> join_answer_;

    std::optional<net::SessionInfo> game_;
    std::optional<Question> report_question_;
    std::optional<uint32_t> listed_id_;
    bool server_hides_running_ = false;
    double next_report_ = 0;
    std::vector<Introduced> introduced_;
};

}  // namespace nfsu::netrace
