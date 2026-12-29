#include "online_play.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "career_store.h"
#include "config/settings.h"
#include "core/log.h"
#include "net/random_token.h"
#include "nfsu_version.h"
#include "options.h"
#include "platform/window.h"
#include "post_race.h"

namespace nfsu::app {
namespace {

// Texts of the original for the ends of a connection.
constexpr uint32_t kNoConnection = 0xca9231e9;  // "Unable to connect. It is possible that a firewall ..."
constexpr uint32_t kGameGone = 0xf89631dd;      // "The game you are trying to join has become invalid."
constexpr uint64_t kLanKey = uint64_t{1} << 63;

uint32_t end_label(net::EndReason reason) {
    switch (reason) {
        case net::EndReason::Full:
            return 0x2fb9e887;  // "Sorry, this game is currently full ..."
        case net::EndReason::Closed:
            return 0xbfde26ec;  // "The host has already started this race! ..."
        case net::EndReason::HostClosed:
            return 0xd23a8f2b;  // "The host has canceled this game or lost connection"
        case net::EndReason::Left:
        case net::EndReason::TimedOut:
        case net::EndReason::Overflow:
            return 0x172d3929;  // "Lost Connection To Host"
        case net::EndReason::ProtocolVersion:
        case net::EndReason::GameVersion:
            return kGameGone;
        case net::EndReason::NoAnswer:
            break;
    }
    return kNoConnection;
}

uint16_t host_port(const Options& opt) {
    return opt.net_port > 0 ? static_cast<uint16_t>(opt.net_port) : net::kDefaultGamePort;
}

uint64_t lan_key(const net::NetAddress& address) {
    return kLanKey | uint64_t{address.ip} << 16 | address.port;
}

std::optional<std::string> other_version(uint32_t game_version, const std::string& text) {
    if (game_version == net_game_version()) return std::nullopt;
    return text;
}

frontend::RaceMode mode_of(uint8_t number) {
    return number < kQuickRaceModes ? static_cast<frontend::RaceMode>(number) : frontend::RaceMode::Circuit;
}

netrace::RacePlan plan_of(const frontend::OnlineRace& race, uint32_t seed) {
    netrace::RacePlan plan;
    plan.track = static_cast<uint16_t>(race.track);
    plan.laps = static_cast<uint8_t>(race.laps);
    plan.reverse = race.reverse;
    plan.knockout = race.mode == frontend::RaceMode::LapKnockout;
    plan.sprint = race.mode == frontend::RaceMode::Sprint;
    if (race.mode == frontend::RaceMode::Drag) plan.mode = DriveMode::Drag;
    if (race.mode == frontend::RaceMode::Drift) plan.mode = DriveMode::Drift;
    plan.seed = seed;
    return plan;
}

frontend::OnlineRace race_of(const netrace::RacePlan& plan) {
    frontend::OnlineRace race;
    race.track = plan.track;
    race.reverse = plan.reverse;
    race.laps = plan.laps;
    race.mode = plan.mode == DriveMode::Drag    ? frontend::RaceMode::Drag
                : plan.mode == DriveMode::Drift ? frontend::RaceMode::Drift
                : plan.knockout                 ? frontend::RaceMode::LapKnockout
                : plan.sprint                   ? frontend::RaceMode::Sprint
                                                : frontend::RaceMode::Circuit;
    return race;
}

}  // namespace

OnlinePlay::OnlinePlay(Context& ctx, frontend::FrontEndFlow& flow) : ctx_(ctx), flow_(flow) {}

std::optional<ModeRequest> OnlinePlay::update() {
    for (const frontend::OnlineRequest& request : flow_.online().take_requests()) take(request);
    if (ctx_.net) {
        if (const std::optional<net::EndReason> reason = ctx_.net->game().ended()) {
            log_line("Online: %s", net::end_reason_text(*reason));
            ctx_.net.reset();
            fail(end_label(*reason));
        } else if (std::optional<ModeRequest> race = ctx_.net->race_request()) {
            return race;
        } else if (ctx_.net->game().is_host()) {
            set_lobby();
            if (lobby_) ctx_.net->set_lobby(*lobby_);
        }
    } else if (asked_lobby_ || flow_.screen() == frontend::Screen::OnlineGames) {
        look_for_games();
        take_join_answer();
    } else {
        stop_looking();
    }
    if (is_online_screen(flow_.screen())) flow_.online().set_view(view());
    return std::nullopt;
}

void OnlinePlay::take(const frontend::OnlineRequest& request) {
    using Kind = frontend::OnlineRequest::Kind;
    switch (request.kind) {
        case Kind::Host:
            host(request.race);
            break;
        case Kind::Join:
            join(request.game);
            break;
        case Kind::JoinAddress:
            join_address(request.address);
            break;
        case Kind::Change:
            if (ctx_.net) ctx_.net->change_plan(plan_of(request.race, static_cast<uint32_t>(net::random_token())));
            break;
        case Kind::Start:
            if (ctx_.net) ctx_.net->start();
            break;
        case Kind::Leave:
            leave();
            break;
    }
}

// The server is a name in most cases. Looking it up takes a while, the list on the LAN works meanwhile.
void OnlinePlay::set_lobby() {
    const std::string& setting = ctx_.settings.lobby;
    if (!lobby_ && !lookup_ && setting != kNoLobby) {
        lobby_ = net::parse_address(setting, net::kDefaultLobbyPort);
        const size_t colon = setting.find(':');
        lobby_port_ = colon == std::string::npos ? net::kDefaultLobbyPort
                                                 : static_cast<uint16_t>(std::stoi(setting.substr(colon + 1)));
        if (!lobby_) lookup_ = std::make_unique<HostLookup>(setting.substr(0, colon));
    }
    if (lobby_ || !lookup_) return;
    if (const auto ip = lookup_->ip()) {
        const net::NetAddress found{*ip, lobby_port_};
        lobby_ = found;
        log_line("Online: lobby server %s is %s", setting.c_str(), net::address_string(found).c_str());
    }
}

void OnlinePlay::look_for_games() {
    set_lobby();
    if (!line_) {
        line_ = open_net_line(ctx_.options, 0);
        // A hidden run stays on this computer.
        const net::NetAddress here{0x7f000001, host_port(ctx_.options)};
        lan_ =
            std::make_unique<net::LanSearch>(line_->transport(), ctx_.options.background ? here : net::kLanBroadcast);
    }
    if (lobby_ && line_->lobby().state() == netrace::LobbyClient::State::Off) {
        line_->lobby().set_server(*lobby_);
        line_->lobby().browse(true);
    }
    lan_hosts_ = lan_->update(ctx_.now);
    line_->update(ctx_.now);
}

void OnlinePlay::stop_looking() {
    lan_.reset();
    line_.reset();
    lan_hosts_.clear();
    asked_lobby_ = false;
}

NetSetup OnlinePlay::own_setup() const {
    NetSetup setup;
    setup.name = net_player_name(ctx_);
    setup.car.car = flow_.car().empty() ? ctx_.options.car : flow_.car();
    setup.car.parts = flow_.ride_parts();
    setup.car.upgrades = flow_.ride_upgrades();
    setup.car.reputation = static_cast<uint32_t>(net_reputation(ctx_));
    setup.from_menu = true;
    setup.report = match_report_when(ctx_);
    return setup;
}

void OnlinePlay::host(const frontend::OnlineRace& race) {
    stop_looking();
    set_lobby();
    NetSetup setup = own_setup();
    setup.plan = plan_of(race, static_cast<uint32_t>(net::random_token()));
    setup.mode = static_cast<uint8_t>(race.mode);
    setup.lobby = lobby_;  // or later, see update()
    try {
        ctx_.net = std::make_shared<NetPlay>(std::move(setup), open_net_line(ctx_.options, host_port(ctx_.options)));
    } catch (const std::runtime_error& e) {
        log_line("Online: %s", e.what());
        fail(kNoConnection);
    }
}

void OnlinePlay::join(uint64_t key) {
    if (key & kLanKey) {
        connect({static_cast<uint32_t>(key >> 16), static_cast<uint16_t>(key)});
        return;
    }
    if (!line_) return;
    line_->lobby().join(static_cast<uint32_t>(key));
    asked_lobby_ = true;
}

void OnlinePlay::take_join_answer() {
    const std::optional<netrace::LobbyClient::JoinAnswer> answer = line_->lobby().take_join_answer();
    if (!answer || !asked_lobby_) return;
    asked_lobby_ = false;
    if (answer->host) {
        connect(*answer->host);
    } else {
        fail(kGameGone);
    }
}

void OnlinePlay::join_address(const std::string& typed) {
    if (const std::optional<net::NetAddress> address = net::parse_address(typed, net::kDefaultGamePort)) {
        connect(*address);
    } else {
        fail(kNoConnection);
    }
}

// Goes on with the line the lobby server knows: only its port is open for the host.
void OnlinePlay::connect(const net::NetAddress& address) {
    lan_.reset();
    std::shared_ptr<NetLine> line = line_ ? std::move(line_) : open_net_line(ctx_.options, 0);
    line->lobby().browse(false);
    line_.reset();
    NetSetup setup = own_setup();
    setup.host = address;
    ctx_.net = std::make_shared<NetPlay>(std::move(setup), std::move(line));
}

void OnlinePlay::leave() {
    ctx_.net.reset();
    stop_looking();
}

void OnlinePlay::fail(uint32_t message) {
    stop_looking();
    flow_.online_failed(message);
}

std::vector<frontend::OnlineGame> OnlinePlay::games() const {
    std::vector<frontend::OnlineGame> out;
    for (const net::LanHost& h : lan_hosts_)
        if (h.info.open)
            out.push_back({lan_key(h.address), h.info.name, mode_of(h.info.mode), h.info.players, h.info.max_players,
                           true, other_version(h.info.game_version, h.info.version)});
    if (!line_) return out;
    // A game in our own network is in both lists. Its address on the internet does not work from the inside.
    const auto on_lan = [this](const net::ListingEntry& e) {
        return std::any_of(lan_hosts_.begin(), lan_hosts_.end(), [&](const net::LanHost& h) {
            return h.info.name == e.name && h.info.mode == e.mode && h.info.max_players == e.max_players;
        });
    };
    for (const net::ListingEntry& e : line_->lobby().games())
        if (!on_lan(e))
            out.push_back({e.id, e.name, mode_of(e.mode), e.players, e.max_players, false,
                           other_version(e.game_version, e.version)});
    return out;
}

frontend::OnlineView OnlinePlay::view() const {
    frontend::OnlineView view;
    view.reputation = net_reputation(ctx_);
    view.games = games();
    view.version = NFSU_VERSION;
    const bool unknown = lookup_ && lookup_->done() && !lookup_->ip();
    view.lobby_down = unknown || (line_ && line_->lobby().state() == netrace::LobbyClient::State::Silent);
    if (!ctx_.net) return view;
    const netrace::NetGame& game = ctx_.net->game();
    frontend::OnlineRoom& room = view.room.emplace();
    room.host = game.is_host();
    if (const auto& plan = game.room()) room.race = race_of(*plan);
    if (!game.self()) return view;
    for (const std::optional<netrace::NetPlayer>& p : game.players()) {
        if (!p || p->gone || !p->described) continue;
        frontend::OnlinePlayer player{p->name, p->car.car, static_cast<int>(p->car.reputation), std::nullopt};
        if (p->latency > 0) player.latency_ms = static_cast<int>(netrace::to_seconds(p->latency) * 2000);
        room.players.push_back(std::move(player));
    }
    return view;
}

}  // namespace nfsu::app
