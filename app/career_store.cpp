#include "career_store.h"

#include <fstream>
#include <sstream>

#include "assets/chunk.h"
#include "core/background.h"
#include "core/file.h"
#include "core/log.h"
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
    std::ifstream f(store->path, std::ios::binary);
    if (f) {
        std::ostringstream text;
        text << f.rdbuf();
        if (store->career->load(text.str()))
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
    // Auch ohne Karriere: die Autos aus CUSTOMIZE RIDE und die Style-Punkte aus dem Schnellrennen.
    if (path.empty() || !career || (!career->active() && career->garage().empty() && career->style_points() == 0))
        return;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (f) f << career->save();
    log_line("Karriere: %s %s", f ? "gespeichert in" : "nicht schreibbar:", path.c_str());
}

}  // namespace nfsu::app
