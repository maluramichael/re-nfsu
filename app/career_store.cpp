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
    if (!opt.career_file.empty())
        store->path = opt.career_file;
    else if (!background_mode())
        store->path = path_join(exe_directory(), "nfsu-career.txt");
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

void CareerStore::save() const {
    // Auch ohne Karriere: die Autos aus CUSTOMIZE RIDE.
    if (path.empty() || !career || (!career->active() && career->garage().empty())) return;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (f) f << career->save();
    log_line("Karriere: %s %s", f ? "gespeichert in" : "nicht schreibbar:", path.c_str());
}

}  // namespace nfsu::app
