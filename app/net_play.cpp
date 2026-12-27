#include "net_play.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <thread>

#include "core/hash.h"
#include "core/log.h"
#include "net/clean_name.h"
#include "platform/window.h"
#include "post_race.h"

namespace nfsu::app {
namespace {

constexpr double kFarewell = 2.0;  // s a host stays for players without the result

// Games of different versions do not play together: they compute the cars differently.
uint32_t game_version() {
    return string_hash(std::string(NFSU_VERSION));
}

netrace::CarDescription own_car(const Options& opt) {
    netrace::CarDescription car;
    car.car = opt.car;
    car.paint = opt.paint;
    car.rim = opt.rim;
    car.upgrades = UpgradeSpec::all(opt.tune);
    return car;
}

netrace::NetGame open_game(const Options& opt, const std::string& name, net::DatagramTransport& line) {
    if (opt.net_host > 0) {
        netrace::HostSettings settings;
        settings.player_name = name;
        settings.info.name = name;
        settings.info.max_players = static_cast<uint8_t>(opt.net_host);
        settings.info.game_version = game_version();
        return {line, settings, own_car(opt)};
    }
    const std::optional<net::NetAddress> host = net::parse_address(opt.net_join, net::kDefaultGamePort);
    if (!host) throw std::runtime_error("-net-join takes an address like 192.0.2.16:3658, not " + opt.net_join);
    return {line, *host, net::JoinRequest{game_version(), name}, own_car(opt)};
}

uint16_t own_port(const Options& opt) {
    if (opt.net_port > 0) return static_cast<uint16_t>(opt.net_port);
    return opt.net_host > 0 ? net::kDefaultGamePort : uint16_t{0};
}

netrace::RacePlan plan_from(const Options& opt, size_t players) {
    netrace::RacePlan plan;
    plan.track = static_cast<uint16_t>(std::atoi(opt.track.c_str()));
    plan.laps = static_cast<uint8_t>((std::min)(opt.laps, 99));
    plan.reverse = opt.reverse;
    plan.difficulty = static_cast<uint8_t>(opt.difficulty);
    plan.seed = plan.track;
    if (opt.event == "drift") plan.mode = DriveMode::Drift;
    if (opt.event == "drag") plan.mode = DriveMode::Drag, plan.laps = 1;
    // One is out per lap, as many laps as it takes until one is left (our own rule, offline there are always four).
    if (opt.event == "knockout") plan.knockout = true, plan.laps = static_cast<uint8_t>(players > 2 ? players - 1 : 1);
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

NetPlay::NetPlay(const Options& opt, const std::string& player_name)
    : options_(opt),
      name_(net::clean_name(opt.net_name.empty() ? player_name : opt.net_name, net::kMaxPlayerNameBytes)),
      socket_({0, own_port(opt)}),
      line_(socket_, {opt.net_delay_ms / 1000.0, opt.net_loss_percent / 100.0}, socket_.port()),
      game_(open_game(opt, name_, line_)) {
    log_line("Net race: %s, port %d", opt.net_host > 0 ? "host" : "player", int(socket_.port()));
}

NetPlay::~NetPlay() {
    constexpr int kSteps = 100;
    for (int i = 0; i < kSteps && complete_ && game_.is_host() && !game_.everyone_knows_result(); ++i) {
        std::this_thread::sleep_for(std::chrono::duration<double>(kFarewell / kSteps));
        update(now_ + kFarewell / kSteps);
    }
    game_.close();
    line_.update(now_ + 60);  // the goodbye does not wait
}

void NetPlay::update(double now) {
    now_ = now;
    game_.update(now);
    line_.update(now);
    announce_when_full();
}

void NetPlay::announce_when_full() {
    if (!game_.is_host() || game_.plan() || !game_.ready()) return;
    if (static_cast<int>(game_.player_count()) < options_.net_host) return;
    game_.announce(plan_from(options_, game_.player_count()));
}

std::string NetPlay::status() const {
    if (game_.is_host())
        return "waiting for players, " + std::to_string(game_.player_count()) + " of " +
               std::to_string(options_.net_host);
    return game_.self() ? "waiting for the host to start" : "connecting to " + options_.net_join;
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
    complete_ = table.complete;
    log_line("Net race: %s: %s", table.complete ? "result" : "so far", result_text(table).c_str());
}

NetWaitMode::NetWaitMode(Context& ctx) : ctx_(ctx) {
    if (!ctx.net) ctx.net = std::make_shared<NetPlay>(ctx.options, player_name(ctx));
}

void NetWaitMode::update(float /*dt*/) {
    const netrace::NetGame& game = ctx_.net->game();
    if (const std::optional<net::EndReason> reason = game.ended())
        throw std::runtime_error(std::string("Net race: ") + net::end_reason_text(*reason));
    if (const std::optional<netrace::RacePlan>& plan = game.plan()) {
        ModeRequest race{"race", std::to_string(plan->track), plan->reverse, true};
        race.car = ctx_.options.car;
        race.event = plan->mode == DriveMode::Drag    ? "drag"
                     : plan->mode == DriveMode::Drift ? "drift"
                     : plan->knockout                 ? "knockout"
                                                      : "circuit";
        request(std::move(race));
        return;
    }
    const std::string status = ctx_.net->status();
    if (status == shown_) return;
    shown_ = status;
    ctx_.window.set_title("nfsu  |  " + status);
    log_line("Net race: %s", status.c_str());
}

}  // namespace nfsu::app
