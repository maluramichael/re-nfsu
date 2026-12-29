#include "netrace/lobby_client.h"

#include <algorithm>
#include <utility>

#include "net/clean_name.h"
#include "net/random_token.h"

namespace nfsu::netrace {
namespace {

constexpr double kAnswerWithin = 1.0;  // s, then the question is asked again
constexpr int kSilentAfter = 4;        // questions without an answer
constexpr double kListEvery = 3.0;     // s between two lists
constexpr uint16_t kMaxPages = 64;     // the server keeps at most 512 games, 8 on a page
constexpr double kMinRefresh = 2.0;    // s, limits for what the server asks for
constexpr double kMaxRefresh = 20.0;
constexpr int kWayPackets = 5;
constexpr double kWayEvery = 0.3;  // s
constexpr size_t kMaxIntroduced = 8;

uint32_t new_nonce() {
    return static_cast<uint32_t>(net::random_token());
}

}  // namespace

void LobbyClient::set_server(const net::NetAddress& server) {
    server_ = server;
    state_ = server.valid() ? State::Asking : State::Off;
}

void LobbyClient::browse(bool on) {
    browsing_ = on;
    if (on) return;
    page_question_.reset();
    gathering_.clear();
    games_.clear();
    page_ = 0;
    next_list_ = 0;
}

void LobbyClient::join(uint32_t id) {
    wanted_ = id;
    join_question_.reset();
    join_answer_.reset();
    if (state_ == State::Off) wanted_.reset(), join_answer_ = JoinAnswer{};
}

std::optional<LobbyClient::JoinAnswer> LobbyClient::take_join_answer() {
    return std::exchange(join_answer_, std::nullopt);
}

void LobbyClient::offer(net::SessionInfo game) {
    if (game.running && !server_hides_running_) return withdraw();
    game.key = game_ ? game_->key : net::random_token();
    game_ = std::move(game);
    report_question_.reset();  // the answer to the old state would put the new one off
    next_report_ = 0;
}

void LobbyClient::withdraw() {
    // Without an answer to wait for: a lost packet only means that the server forgets the game a little later.
    if (game_ && state_ != State::Off) line_.send(server_, net::encode_unregister(new_nonce(), game_->key));
    game_.reset();
    listed_id_.reset();
    report_question_.reset();
}

void LobbyClient::update(double now) {
    now_ = now;
    open_ways();
    if (state_ == State::Off) return;
    if (browsing_ && now >= next_list_) ask_for_page();
    if (wanted_) ask_for_host();
    if (game_ && now >= next_report_) report_game();
}

const LobbyClient::Question* LobbyClient::due(std::optional<Question>& question) {
    if (question && now_ - question->asked < kAnswerWithin) return nullptr;
    Question& asked = question ? *question : question.emplace(Question{new_nonce(), 0, 0});
    if (asked.tries >= kSilentAfter) state_ = State::Silent;
    asked.asked = now_;
    ++asked.tries;
    return &asked;
}

void LobbyClient::ask_for_page() {
    if (const Question* q = due(page_question_)) line_.send(server_, net::encode_list(q->nonce, page_));
}

void LobbyClient::ask_for_host() {
    if (!wanted_) return;
    const uint32_t wanted = *wanted_;
    const Question* q = due(join_question_);
    if (!q) return;
    if (q->tries > kSilentAfter) {
        wanted_.reset();
        join_question_.reset();
        join_answer_ = JoinAnswer{};
        return;
    }
    line_.send(server_, net::encode_join(q->nonce, wanted));
}

void LobbyClient::report_game() {
    if (!game_) return;
    const net::SessionInfo& game = *game_;
    if (const Question* q = due(report_question_)) line_.send(server_, net::encode_register(q->nonce, game));
}

void LobbyClient::open_ways() {
    for (Introduced& i : introduced_) {
        if (now_ < i.next) continue;
        line_.send(i.player, {0});  // no packet of the game protocol, the player drops it
        i.next = now_ + kWayEvery;
        --i.left;
    }
    introduced_.erase(
        std::remove_if(introduced_.begin(), introduced_.end(), [](const Introduced& i) { return i.left <= 0; }),
        introduced_.end());
}

std::optional<net::Datagram> LobbyClient::receive() {
    while (std::optional<net::Datagram> packet = line_.receive()) {
        if (!net::is_lobby_packet(packet->data.data(), packet->data.size())) return packet;
        if (state_ != State::Off && packet->addr == server_) handle(*packet);
    }
    return std::nullopt;
}

void LobbyClient::handle(const net::Datagram& packet) {
    net::ByteReader reader(packet.data.data(), packet.data.size());
    net::LobbyHeader header;
    if (!net::read_lobby_header(reader, &header)) return;
    const auto answers = [&header](const std::optional<Question>& q) { return q && q->nonce == header.nonce; };
    switch (header.type) {
        case net::LobbyMsg::Listing:
            if (answers(page_question_)) take_page(reader);
            break;
        case net::LobbyMsg::JoinInfo:
            if (answers(join_question_)) take_host(reader);
            break;
        case net::LobbyMsg::Registered: {
            net::RegisteredMsg msg;
            if (!answers(report_question_) || !net::decode_registered(reader, &msg)) break;
            answered();
            report_question_.reset();
            listed_id_ = msg.id;
            server_hides_running_ = msg.hides_running;
            next_report_ = now_ + std::clamp(double(msg.refresh_seconds), kMinRefresh, kMaxRefresh);
            break;
        }
        case net::LobbyMsg::Refused:
            if (!answers(report_question_)) break;
            answered();
            report_question_.reset();
            listed_id_.reset();
            next_report_ = now_ + kMaxRefresh;
            break;
        case net::LobbyMsg::Introduce:
            introduce(reader);
            break;
        case net::LobbyMsg::Register:
        case net::LobbyMsg::Unregister:
        case net::LobbyMsg::List:
        case net::LobbyMsg::Join:
            break;  // only a server gets these
    }
}

void LobbyClient::answered() {
    state_ = State::Online;
}

void LobbyClient::take_page(net::ByteReader& reader) {
    net::ListingMsg msg;
    if (!net::decode_listing(reader, &msg) || msg.page != page_) return;
    answered();
    page_question_.reset();
    for (net::ListingEntry& e : msg.entries) {
        e.name = net::clean_name(e.name, net::kMaxSessionNameBytes);
        e.version = net::clean_name(e.version, net::kMaxVersionBytes);
        gathering_.push_back(std::move(e));
    }
    if (++page_ < (std::min)(msg.pages, kMaxPages)) return;
    games_ = std::exchange(gathering_, {});
    page_ = 0;
    next_list_ = now_ + kListEvery;
}

void LobbyClient::take_host(net::ByteReader& reader) {
    net::AddressMsg msg;
    if (!net::decode_address_msg(reader, &msg) || msg.id != wanted_) return;
    answered();
    wanted_.reset();
    join_question_.reset();
    const net::NetAddress host{msg.ip, msg.port};
    join_answer_ = JoinAnswer{host.valid() ? std::optional(host) : std::nullopt};
}

void LobbyClient::introduce(net::ByteReader& reader) {
    net::AddressMsg msg;
    if (!net::decode_address_msg(reader, &msg) || !listed_id_ || msg.id != *listed_id_) return;
    const net::NetAddress player{msg.ip, msg.port};
    const bool known =
        std::any_of(introduced_.begin(), introduced_.end(), [&](const Introduced& i) { return i.player == player; });
    if (player.valid() && !known && introduced_.size() < kMaxIntroduced)
        introduced_.push_back({player, kWayPackets, now_});
}

}  // namespace nfsu::netrace
