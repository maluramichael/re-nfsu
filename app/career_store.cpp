#include "career_store.h"

#include <optional>

#include "assets/chunk.h"
#include "core/background.h"
#include "core/file.h"
#include "core/log.h"
#include "display.h"
#include "mode.h"
#include "options.h"

namespace nfsu::app {

std::unique_ptr<CareerStore> CareerStore::open(const Options& opt) {
    auto store = std::make_unique<CareerStore>();
    try {
        const ChunkFile frontb = ChunkFile::load(path_join(opt.data_dir, "FrontEnd\\FrontB.lzc"));
        store->career = std::make_unique<Career>(load_career_events(frontb), load_upgrade_prices(frontb));
        store->presets = load_car_presets(frontb);
    } catch (const std::exception& e) {
        log_line("Karriere: keine Eventdaten (%s)", e.what());
        return nullptr;
    }
    const std::string own_save = path_join(program_directory(), "nfsu-career.txt");
    if (!opt.profile_dir.empty())
        store->profiles = std::make_unique<Profiles>(opt.profile_dir);
    else if (opt.career_file.empty() && opt.keys.empty() && !background_mode())
        store->profiles = std::make_unique<Profiles>(path_join(program_directory(), "nfsu-profiles"), own_save);
    if (store->profiles) {
        log_line("Karriere: Spielerprofile, %u vorhanden", unsigned(store->profiles->names().size()));
        return store;
    }
    if (!opt.career_file.empty())
        store->path = opt.career_file;
    else if (!background_mode())
        store->path = own_save;
    if (store->path.empty()) {
        log_line("Karriere: Hintergrundmodus, kein Spielstand");
        return store;
    }
    if (const std::optional<std::string> text = read_text_file(store->path)) {
        if (store->career->load(*text))
            log_line("Karriere: Spielstand %s, Bargeld %.0f, Auto %s", store->path.c_str(), store->career->cash(),
                     store->career->car().c_str());
        else
            log_line("Karriere: Spielstand %s unbrauchbar (Version oder Prüfsumme), neue Karriere beim Start",
                     store->path.c_str());
    }
    return store;
}

std::string CareerStore::player_name() const {
    return profiles && !profiles->current().empty() ? profiles->current() : "Player";
}

void CareerStore::save() const {
    if (profiles) {
        if (career) profiles->save(*career);
        return;
    }
    // Auch ohne Karriere: die Autos aus CUSTOMIZE RIDE, die Style-Punkte und Bestzeiten aus dem Schnellrennen.
    if (path.empty() || !career ||
        (!career->active() && career->garage().empty() && career->style_points() == 0 && career->records().empty()))
        return;
    const bool ok = write_text_file(path, career->save());
    log_line("Karriere: %s %s", ok ? "gespeichert in" : "nicht schreibbar:", path.c_str());
}

bool save_options_to_profile(const Context& ctx) {
    // During a teleporter jump career is a copy without profiles; the options still belong to the player.
    Profiles* profiles = ctx.home_career ? ctx.home_career->profiles.get() : nullptr;
    if (!profiles || profiles->current().empty()) return false;
    profiles->save_options(ctx.settings.options);
    return true;
}

void save_options(const Context& ctx) {
    if (!save_options_to_profile(ctx)) ctx.display.save_options(ctx.settings.options);
}

}  // namespace nfsu::app
