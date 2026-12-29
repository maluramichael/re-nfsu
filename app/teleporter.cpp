#include "teleporter.h"

#include <stdexcept>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "career_direct.h"
#include "career_store.h"
#include "config/menu_entries.h"
#include "core/file.h"
#include "core/log.h"
#include "options.h"

namespace nfsu::app {

Teleporter::Teleporter(Context& ctx) : ctx_(ctx) {
    if (!ctx.home_career || !ctx.home_career->career) throw std::runtime_error("no career data");
    const ChunkFile globalb = ChunkFile::load(path_join(ctx.options.data_dir, "Global\\GLOBALB.BUN"));
    const std::vector<frontend::TrackInfo> table = frontend::load_track_table(globalb);
    const CarTypeInfo car = load_car_types(globalb).at(kCareerStartCar);
    start_car_ = car.name;
    start_price_ = car.price;
    tracks_ = teleport_tracks(table, ctx.options.data_dir);
    for (const CareerEvent& e : ctx.home_career->career->events()) {
        if (e.stages.empty()) continue;
        events_.push_back(e.id);
        event_names_.push_back(teleport_event_label(e, table));
    }
    if (tracks_.empty() || events_.empty()) throw std::runtime_error("no tracks or events");
    for (const TeleportTrack& t : tracks_) track_pointers_.push_back(t.label.c_str());
    for (const std::string& name : event_names_) event_pointers_.push_back(name.c_str());
}

std::vector<re::menu::Entry> Teleporter::entries() const {
    return teleporter_entries(event_pointers_, track_pointers_);
}

std::shared_ptr<CareerStore> Teleporter::own_copy(TeleportKit kit) const {
    CareerStore& own = *ctx_.home_career;
    own.run.reset();  // a race of the player's own career left by the jump is dropped, nothing is booked or saved
    auto store = std::make_shared<CareerStore>();  // without path and profiles: save() writes nothing
    store->career = std::make_unique<Career>(teleport_career(*own.career, kit, start_car_, start_price_));
    store->presets = own.presets;
    return store;
}

ModeRequest Teleporter::event_jump(const std::shared_ptr<CareerStore>& store, uint32_t event) const {
    const int difficulty = store->career->active() ? store->career->difficulty() : ctx_.options.difficulty;
    return begin_career_event(*store, event, difficulty);
}

namespace {

// A quick race with the car of the jump.
ModeRequest track_jump(const CareerStore& store, const TeleportTrack& track, bool reverse) {
    const Career& c = *store.career;
    ModeRequest r{"race", std::to_string(track.id), reverse, true};
    r.event = race_event_name(track.mode);
    r.car = c.car();
    r.has_levels = true;
    r.levels = c.levels();
    r.junkman = c.junkman();
    r.turbo_brand = c.turbo_brand();
    r.car_parts = c.garage().career;
    return r;
}

}  // namespace

std::optional<ModeRequest> Teleporter::jump(const std::string& id, const re::menu::Menu& menu) const {
    const bool event = id == "tp_go_event";
    if (!event && id != "tp_go_track") return std::nullopt;
    const auto store = own_copy(static_cast<TeleportKit>(menu.value("tp_kit")));
    ModeRequest r = event ? event_jump(store, events_.at(size_t(menu.value("tp_event"))))
                          : track_jump(*store, tracks_.at(size_t(menu.value("tp_track"))), menu.value("tp_reverse"));
    r.sandbox = store;
    log_line("Teleporter: %s, Auto %s", event ? "career event" : "track", store->career->car().c_str());
    return r;
}

}  // namespace nfsu::app
