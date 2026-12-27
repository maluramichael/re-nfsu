#pragma once
// PLAY ONLINE between the menu and the network: looks for games on the LAN and on the lobby server, hosts and joins,
// and starts the race once the host has (docs/module-net.md "The menu").
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/front_end_flow.h"
#include "mode.h"
#include "net/lan_search.h"
#include "net_play.h"
#include "platform/host_lookup.h"

namespace nfsu::app {

class OnlinePlay {
public:
    // flow must live longer.
    OnlinePlay(Context& ctx, frontend::FrontEndFlow& flow);
    // Once per frame. Gives the race as soon as the host has started it.
    std::optional<ModeRequest> update();

private:
    void take(const frontend::OnlineRequest& request);
    void look_for_games();
    void stop_looking();
    void set_lobby();
    void host(const frontend::OnlineRace& race);
    void join(uint64_t key);
    void join_address(const std::string& typed);
    void connect(const net::NetAddress& address);
    void leave();
    void fail(uint32_t message);
    void take_join_answer();
    NetSetup own_setup() const;
    frontend::OnlineView view() const;
    std::vector<frontend::OnlineGame> games() const;

    Context& ctx_;
    frontend::FrontEndFlow& flow_;
    std::optional<net::NetAddress> lobby_;  // once its name is known
    std::unique_ptr<HostLookup> lookup_;
    uint16_t lobby_port_ = 0;
    std::shared_ptr<NetLine> line_;  // while we look, afterwards it belongs to Context::net
    std::unique_ptr<net::LanSearch> lan_;
    std::vector<net::LanHost> lan_hosts_;
    bool asked_lobby_ = false;  // waits for the address of the game the player has chosen
};

}  // namespace nfsu::app
