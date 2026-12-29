#include "net_play.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <thread>

#include "career_store.h"
#include "core/background.h"
#include "core/hash.h"
#include "core/log.h"
#include "game/online_reputation.h"
#include "net/clean_name.h"
#include "nfsu_version.h"
#include "platform/window.h"
#include "post_race.h"

namespace nfsu::app {
namespace {

constexpr double kFarewell = 2.0;  // s a host stays for players without the result

netrace::CarDescription own_car(const Options& opt) {
    netrace::CarDescription car;
    car.car = opt.car;
    car.paint = opt.paint;
    car.rim = opt.rim;
    car.upgrades = UpgradeSpec::all(opt.tune);
    return car;
}

netrace::NetGame open_game(const NetSetup& setup, net::DatagramTransport& line) {
    if (setup.host) return {line, *setup.host, net::JoinRequest{net_game_version(), setup.name}, setup.car};
    netrace::HostSettings settings;
    settings.player_name = setup.name;
    settings.info.name = setup.name;
    settings.info.max_players = static_cast<uint8_t>(setup.max_players);
    settings.info.mode = setup.mode;
    settings.info.game_version = net_game_version();
    settings.info.version = NFSU_VERSION;
    return {line, settings, setup.car};
}

netrace::RacePlan plan_from(const Options& opt) {
    netrace::RacePlan plan;
    plan.track = static_cast<uint16_t>(std::atoi(opt.track.c_str()));
    plan.laps = static_cast<uint8_t>((std::min)(opt.laps, 99));
    plan.reverse = opt.reverse;
    plan.difficulty = static_cast<uint8_t>(opt.difficulty);
    plan.seed = plan.track;
    if (opt.event == "drift") plan.mode = DriveMode::Drift;
    if (opt.event == "drag") plan.mode = DriveMode::Drag;
    plan.sprint = opt.event == "sprint";
    if (opt.event == "drag" || plan.sprint) plan.laps = 1;
    plan.knockout = opt.event == "knockout";
    return plan;
}

const char* ending_text(netrace::Ending ending) {
    switch (ending) {
        case netrace::Ending::Running:
            return "racing";
        case netrace::Ending::Finished:
            return "finished";
        case netrace::Ending::KnockedOut:
            return "knocked out";
        case netrace::Ending::BlownEngine:
            return "blown engine";
        case netrace::Ending::Totaled:
            return "totaled";
        case netrace::Ending::Disconnected:
            return "disconnected";
    }
    return "?";
}

}  // namespace

bool net_play_wanted(const Options& opt) {
    return opt.net_host > 0 || !opt.net_join.empty();
}

uint32_t net_game_version() {
    return string_hash(NFSU_VERSION " race " + std::to_string(netrace::kRaceProtocolVersion));
}

std::string net_player_name(const Context& ctx) {
    const std::string& wanted = ctx.options.net_name;
    return net::clean_name(wanted.empty() ? player_name(ctx) : wanted, net::kMaxPlayerNameBytes);
}

int net_reputation(const Context& ctx) {
    return ctx.career && ctx.career->career ? ctx.career->career->online_reputation() : kLowestReputation;
}

re::match::When match_report_when(const Context& ctx) {
    const Options& opt = ctx.options;
    const bool test = opt.background || opt.autopilot || opt.autodrive || opt.showcase || opt.net_delay_ms > 0 ||
                      opt.net_loss_percent > 0;
    return {ctx.settings.match_report, test || background_mode()};
}

ModeRequest menu_after_race(const Context& ctx) {
    ModeRequest menu{"menu", "", false, false};
    menu.online = ctx.net && ctx.net->from_menu();
    return menu;
}

NetSetup net_setup_from(const Context& ctx) {
    const Options& opt = ctx.options;
    NetSetup setup;
    setup.name = net_player_name(ctx);
    setup.car = own_car(opt);
    setup.car.reputation = static_cast<uint32_t>(net_reputation(ctx));
    setup.report = match_report_when(ctx);
    if (opt.net_host > 0) {
        setup.plan = plan_from(opt);
        setup.max_players = setup.start_with = opt.net_host;
        return setup;
    }
    setup.host = net::parse_address(opt.net_join, net::kDefaultGamePort);
    if (!setup.host) throw std::runtime_error("-net-join takes an address like 192.0.2.16:3658, not " + opt.net_join);
    return setup;
}

std::shared_ptr<NetLine> open_net_line(const Options& opt, uint16_t port) {
    return std::make_shared<NetLine>(port,
                                     netrace::LineQuality{opt.net_delay_ms / 1000.0, opt.net_loss_percent / 100.0});
}

NetPlay::NetPlay(NetSetup setup, std::shared_ptr<NetLine> line)
    : setup_(std::move(setup)), line_(std::move(line)), game_(open_game(setup_, line_->transport())) {
    if (!setup_.host) game_.set_room(setup_.plan);
    if (setup_.lobby) line_->lobby().set_server(*setup_.lobby);
    log_line("Net race: %s, port %d", setup_.host ? "player" : "host", int(line_->port()));
}

NetPlay::~NetPlay() {
    constexpr int kSteps = 100;
    for (int i = 0; i < kSteps && table_.complete && game_.is_host() && !game_.everyone_knows_result(); ++i) {
        std::this_thread::sleep_for(std::chrono::duration<double>(kFarewell / kSteps));
        update(now_ + kFarewell / kSteps);
    }
    send_report(table_.complete);
    game_.close();
    if (players_in_lobby_ > 0) line_->lobby().withdraw();
    line_->update(now_ + 60);  // the goodbye does not wait
}

void NetPlay::update(double now) {
    now_ = now;
    game_.update(now);
    if (game_.self() && game_.player_count() != players_logged_) {
        players_logged_ = game_.player_count();
        log_line("Net race: %d players", static_cast<int>(players_logged_));
    }
    announce_when_full();
    show_in_lobby();
    if (game_.is_host()) match_.watch(game_, now);
    report_.pump(now);
    line_->update(now);
}

std::unique_ptr<net::LoadKeepAlive> NetPlay::keep_alive_while_loading() {
    return std::make_unique<net::LoadKeepAlive>(line_->direct(), game_.signs_of_life(), net::LinkTiming().keep_alive);
}

void NetPlay::announce_when_full() {
    if (setup_.start_with > 0 && static_cast<int>(game_.player_count()) >= setup_.start_with) start();
}

void NetPlay::set_lobby(const net::NetAddress& server) {
    if (setup_.lobby) return;
    setup_.lobby = server;
    line_->lobby().set_server(server);
}

bool NetPlay::start() {
    const size_t players = game_.player_count();
    if (!game_.is_host() || game_.plan() || !game_.ready() || players < 2) return false;
    netrace::RacePlan plan = setup_.plan;
    // One is out per lap, as many laps as it takes until one is left (our own rule, offline there are always four).
    if (plan.knockout) plan.laps = static_cast<uint8_t>(players - 1);
    game_.announce(plan);
    return true;
}

void NetPlay::change_plan(const netrace::RacePlan& plan) {
    setup_.plan = plan;
    game_.set_room(plan);
}

void NetPlay::show_in_lobby() {
    if (!setup_.lobby) return;
    const bool running = game_.plan().has_value();
    const size_t players = table_.complete ? 0 : game_.player_count();
    if (players == players_in_lobby_ && running == running_in_lobby_) return;
    players_in_lobby_ = players;
    running_in_lobby_ = running;
    if (players == 0) {  // the race is over
        line_->lobby().withdraw();
        return;
    }
    net::SessionInfo info;
    info.players = static_cast<uint8_t>(players);
    info.max_players = static_cast<uint8_t>(setup_.max_players);
    info.mode = setup_.mode;
    info.game_version = net_game_version();
    info.version = NFSU_VERSION;
    info.name = setup_.name;
    info.running = running;
    line_->lobby().offer(info);
}

void NetPlay::send_report(bool complete) {
    if (!setup_.lobby) return;
    const std::optional<re::match::Record> record = match_.take(NFSU_VERSION, complete);
    if (!record) return;
    re::match::When when = setup_.report;
    // A lobby server on this computer is one of a test: nothing leaves the machine.
    if (setup_.lobby->ip >> 24 == 127) when.unattended = false;
    report_.start(*record, when, setup_.lobby->ip, setup_.lobby->port, now_,
                  [](const std::string& text) { log_line("%s", text.c_str()); });
}

std::string NetPlay::status() const {
    if (game_.is_host())
        return "waiting for players, " + std::to_string(game_.player_count()) + " of " +
               std::to_string(setup_.max_players);
    if (game_.self() || !setup_.host) return "waiting for the host to start";
    return "connecting to " + net::address_string(*setup_.host);
}

std::optional<ModeRequest> NetPlay::race_request() const {
    const std::optional<netrace::RacePlan>& plan = game_.plan();
    if (!plan) return std::nullopt;
    ModeRequest race{"race", std::to_string(plan->track), plan->reverse, true};
    race.car = setup_.car.car;
    race.car_parts = setup_.car.parts;
    race.event = plan->mode == DriveMode::Drag    ? "drag"
                 : plan->mode == DriveMode::Drift ? "drift"
                 : plan->knockout                 ? "knockout"
                                                  : "circuit";
    return race;
}

int NetPlay::reputation_after(int laps) const {
    std::vector<ReputationEntry> entries;
    size_t own = 0;
    for (size_t i = 0; i < table_.players.size(); ++i) {
        const std::optional<netrace::PlayerResult>& r = table_.players[i];
        const std::optional<netrace::NetPlayer>& p = game_.players()[i];
        if (!r || !p) continue;
        if (i == game_.number()) own = entries.size();
        entries.push_back({static_cast<int>(p->car.reputation), r->place, r->ending == netrace::Ending::Finished});
    }
    const std::optional<netrace::RacePlan>& plan = game_.plan();
    if (entries.empty() || !plan) return static_cast<int>(setup_.car.reputation);
    return reputation_after_race(entries, own, laps, plan->track);
}

const netrace::CarDescription& NetPlay::car_of_racer(size_t k) const {
    const uint8_t self = game_.number();
    for (size_t i = 0, racer = 1; i < game_.players().size(); ++i) {
        const std::optional<netrace::NetPlayer>& p = game_.players()[i];
        if (p && (i == self ? 0 : racer++) == k) return p->car;
    }
    throw std::out_of_range("Net race: no such racer");
}

std::string NetPlay::result_text(const netrace::RaceTable& table) const {
    std::string out;
    for (int place = 0; place <= net::kMaxPlayers; ++place)
        for (size_t i = 0; i < table.players.size(); ++i) {
            const std::optional<netrace::PlayerResult>& r = table.players[i];
            const std::optional<netrace::NetPlayer>& p = game_.players()[i];
            if (!r || !p || r->place != place) continue;
            char line[128];
            std::snprintf(line, sizeof(line), "%s%d. %s %s %.3f s, %.0f points", out.empty() ? "" : "; ", place,
                          p->name.c_str(), ending_text(r->ending), netrace::to_seconds(r->time),
                          static_cast<double>(r->points));
            out += line;
        }
    return out;
}

void NetPlay::show_table(const netrace::RaceTable& table) {
    table_ = table;
    if (table.complete) send_report(true);
    log_line("Net race: %s: %s", table.complete ? "result" : "so far", result_text(table).c_str());
}

NetWaitMode::NetWaitMode(Context& ctx) : ctx_(ctx) {
    if (ctx.net) return;
    const Options& opt = ctx.options;
    const uint16_t port = opt.net_port > 0   ? static_cast<uint16_t>(opt.net_port)
                          : opt.net_host > 0 ? net::kDefaultGamePort
                                             : uint16_t{0};
    ctx.net = std::make_shared<NetPlay>(net_setup_from(ctx), open_net_line(opt, port));
}

void NetWaitMode::update(float /*dt*/) {
    if (const std::optional<net::EndReason> reason = ctx_.net->game().ended())
        throw std::runtime_error(std::string("Net race: ") + net::end_reason_text(*reason));
    if (std::optional<ModeRequest> race = ctx_.net->race_request()) {
        request(std::move(*race));
        return;
    }
    const std::string status = ctx_.net->status();
    if (status == shown_) return;
    shown_ = status;
    ctx_.window.set_title("nfsu  |  " + status);
    log_line("Net race: %s", status.c_str());
}

}  // namespace nfsu::app
