// -mode race between games: the part of RaceSession that talks to the connection (net_play.h).
#include "net_play.h"
#include "race_mode.h"

namespace nfsu::app {

void RaceSession::start_net_race() {
    net_race_ = std::make_unique<netrace::NetRace>(ctx_.net->game(), *sim_);
}

float RaceSession::update_net_race(const VehicleControls& controls, float dt) {
    const double before = net_race_->simulated();
    sim_->set_player_controls(controls);
    net_race_->update();
    log_events();
    if (net_race_->take_table_change()) {
        ctx_.net->show_table(net_race_->table());
        if (post_) post_->refresh();
    }
    if (net_race_->simulated() <= 0) return dt;  // still waiting for the start signal, only the picture moves
    // The countdown of the display belongs to the first step, which may be a longer one.
    if (countdown_begin_ == 0) countdown_begin_ = clock_;
    return static_cast<float>(net_race_->simulated() - before);
}

}  // namespace nfsu::app
