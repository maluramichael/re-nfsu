#pragma once
// The jumps of the Teleporter tab (internal_menu.h): turns the chosen rows into a race request that runs on a career
// of its own (frontend/teleport.h), so no save of the player is written by it.
#include <optional>
#include <string>
#include <vector>

#include "frontend/teleport.h"
#include "mode.h"
#include "re/menu.h"

namespace nfsu::app {

class Teleporter {
public:
    // Reads the tracks and events of the game data. Throws without them.
    explicit Teleporter(Context& ctx);
    Teleporter(const Teleporter&) = delete;
    Teleporter& operator=(const Teleporter&) = delete;
    Teleporter(Teleporter&&) = delete;
    Teleporter& operator=(Teleporter&&) = delete;
    ~Teleporter() = default;

    // Rows of the tab; the names they point to live as long as this object.
    std::vector<re::menu::Entry> entries() const;
    // The action row id of the menu as a mode request, nullopt for another row.
    std::optional<ModeRequest> jump(const std::string& id, const re::menu::Menu& menu) const;

private:
    ModeRequest event_jump(const std::shared_ptr<CareerStore>& store, uint32_t event) const;
    std::shared_ptr<CareerStore> own_copy(TeleportKit kit) const;

    Context& ctx_;
    std::vector<TeleportTrack> tracks_;
    std::vector<uint32_t> events_;
    std::vector<std::string> event_names_;
    std::vector<const char*> track_pointers_, event_pointers_;
    std::string start_car_;
    int start_price_ = 0;
};

}  // namespace nfsu::app
