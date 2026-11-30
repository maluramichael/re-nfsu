#include "frontend/front_end_flow.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/chunk.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

constexpr const char* kMainMenu = "MU_Main_PC.fng";
constexpr const char* kModeSelect = "MU_QuickRaceModeSelect.fng";
constexpr const char* kTrackSelect = "MU_QuickRaceTrackSelect.fng";
constexpr const char* kBrowserBack = "MU_HorizontalBrowserBack.fng";
constexpr uint32_t kQuickRaceButton = 0xde511657;  // Objekt "QuickRace" in MU_Main_PC (frontend_menu.md)

// Modusknöpfe wie Screen_MU_QuickRaceModeSelect::SetupModeButtons 0x4b70c0: der Reihe nach Mode_1.. mit
// Beschriftung (Sprachtext-Hash) und Beschreibung (für das Objekt "Description", FUN_004b7a30).
// Das Spiel zeigt einen Modus nur, wenn er freigeschaltet ist (Bytes 0x75899e, 0x7589be, 0x758aa6,
// 0x758ad2, 0x7589de, 0x7589fe); hier sind alle frei.
struct ModeEntry {
    RaceMode mode;
    uint32_t label;
    uint32_t description;
};
constexpr ModeEntry kModes[] = {
    {RaceMode::Circuit, 0xd14b7fcd, 0xf167c5b0},      // QUICKRACE_MODE_CIRCUIT, DESC_CIRCUIT
    {RaceMode::Sprint, 0x817e429a, 0x4467d81d},       // QUICKRACE_MODE_SPRINT, DESC_SPRINT
    {RaceMode::Drag, 0x8d9a96d8, 0x330aef9b},         // QUICKRACE_MODE_DRAG, MODE_RACE_DRAG-Text
    {RaceMode::Drift, 0x40ed9413, 0x94690536},        // QUICKRACE_MODE_DRIFT, DESC_DRIFT
    {RaceMode::LapKnockout, 0x7019fb10, 0x33039093},  // QUICKRACE_MODE_LAP_KO
    {RaceMode::FreeRun, 0xcc4e72b1, 0x79c8e073},      // QUICKRACE_MODE_FREERUN, DESC_FREE_RUN
};
constexpr int kModeSlots = 7;  // Mode_1 .. Mode_7 im Paket

const FengPackage& require(const std::vector<FengPackage>& pkgs, const char* name) {
    const FengPackage* p = find_package(pkgs, name);
    if (!p) throw std::runtime_error(std::string("FEng-Paket fehlt: ") + name);
    return *p;
}

}  // namespace

FrontEndFlow::FrontEndFlow(std::vector<FengPackage> packages, LanguageTable language, std::vector<TrackInfo> tracks)
    : packages_(std::move(packages)), language_(std::move(language)), tracks_(std::move(tracks)) {
    require(packages_, kMainMenu);
    require(packages_, kModeSelect);
    require(packages_, kTrackSelect);
    require(packages_, kBrowserBack);
    show(Screen::MainMenu);
}

FrontEndFlow FrontEndFlow::load(const std::string& data_dir, const std::string& language) {
    std::vector<FengPackage> pkgs = load_feng_packages(ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc")));
    LanguageTable lang = LanguageTable::load(ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin")));
    std::vector<TrackInfo> tracks = load_track_table(ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN")));
    return FrontEndFlow(std::move(pkgs), std::move(lang), std::move(tracks));
}

int FrontEndFlow::object(const char* name) const { return player_->package().find_object(feng_hash(name)); }

void FrontEndFlow::show(Screen screen) {
    const char* name = screen == Screen::MainMenu ? kMainMenu : screen == Screen::ModeSelect ? kModeSelect : kTrackSelect;
    background_.reset();
    if (screen == Screen::TrackSelect) {
        background_ = std::make_unique<PackagePlayer>(require(packages_, kBrowserBack));
        // "S"-Marke (Upgrade_Level_Stock.tga) gehört zum Teile-Browser der Garage; welche Seite sie zeigt,
        // steuert Screen_MU_HorizontalBrowserBack::SetPageState 0x4f9b70 (nicht gelesen). Hier aus.
        background_->set_visible(background_->package().find_object(feng_hash("UpgradeLevelIcon")), false);
    }
    player_ = std::make_unique<PackagePlayer>(require(packages_, name));
    screen_ = screen;
    log_line("Frontend: %s", name);
    if (screen == Screen::MainMenu) player_->set_focus(player_->package().find_object(kQuickRaceButton));
    else if (screen == Screen::ModeSelect) setup_mode_select();
    else setup_track_select();
}

void FrontEndFlow::hide_named(const std::string& prefix) {
    const std::vector<FengObject>& objs = player_->package().objects;
    for (size_t i = 0; i < objs.size(); ++i)
        if (objs[i].name.compare(0, prefix.size(), prefix) == 0) player_->set_visible(int(i), false);
}

void FrontEndFlow::setup_mode_select() {
    // Kopfzeile "SPLIT-SCREEN" gilt nur für zwei Spieler ([0x777b4c] == 4, Caliko06 names_frontend.tsv).
    hide_named("splitscreenheader");
    mode_buttons_.clear();
    for (int n = 1; n <= kModeSlots; ++n) {
        const int o = object(("Mode_" + std::to_string(n)).c_str());
        player_->set_visible(o, false);
        player_->set_enabled(o, false);
    }
    int slot = 1;
    int focus = -1;
    for (const ModeEntry& e : kModes) {
        // FUN_004b6fe0 graut einen Modus ohne Strecken aus (FUN_004ab5c0 zählt Strecken mit Maskenbit).
        bool has_track = false;
        for (const TrackInfo& t : tracks_) has_track = has_track || t.allows(e.mode);
        if (!has_track) continue;
        const int o = object(("Mode_" + std::to_string(slot++)).c_str());
        if (o < 0) break;
        player_->set_visible(o, true);
        player_->set_enabled(o, true);
        player_->set_label(o, e.label);
        mode_buttons_.push_back({o, e.mode});
        if (focus < 0 || e.mode == mode_) focus = o;  // zuletzt gewählter Modus, sonst der erste
    }
    player_->set_focus(focus);
    on_focus_changed();
}

void FrontEndFlow::on_focus_changed() {
    if (screen_ != Screen::ModeSelect) return;
    for (const auto& [o, m] : mode_buttons_) {
        if (o != player_->focus()) continue;
        for (const ModeEntry& e : kModes)
            if (e.mode == m) player_->set_label(object("Description"), e.description);
    }
}

void FrontEndFlow::setup_track_select() {
    // Teile, die der Spielcode nur bei Bedarf zeigt: Controller-Hinweis, Schloss, Rückwärts-Symbol,
    // Zwei-Spieler-Kopf, Mehrstreckenliste und die Schwierigkeitsanzeige. Hier: ein Spieler, vorwärts.
    for (const char* name : {"ControllerMessage", "LockedIcon", "Track_Reverse", "SplitScreen", "MultiTrackSelect_Group",
                             "Difficulty", "Level"})
        hide_named(name);
    // Vorschaubilder: die fünf track_thumb-Objekte, die nach Init in der Reihe oben stehen (y = -204,
    // x = -233 .. 228; die Mitte heißt track_thumb_master). Das Spiel setzt dort die Streckenbilder ein.
    thumbs_.clear();
    for (size_t i = 0; i < player_->object_count(); ++i) {
        const std::string& n = player_->package().objects[i].name;
        if (n.compare(0, 11, "track_thumb") != 0) continue;
        const WorldTransform w = player_->world(int(i));
        if (std::fabs(w.origin_x) <= 320 && std::fabs(w.origin_y + 204) < 10) thumbs_.push_back(int(i));
    }
    std::sort(thumbs_.begin(), thumbs_.end(),
              [&](int a, int b) { return player_->world(a).origin_x < player_->world(b).origin_x; });
    const int previous = track_ids_.empty() ? 0 : track_id();
    track_ids_.clear();
    track_index_ = 0;
    for (const TrackInfo& t : tracks_) {
        if (!t.allows(mode_) || !language_.find(string_hash(track_name_label(t.id)))) continue;
        if (t.id == previous) track_index_ = track_ids_.size();
        track_ids_.push_back(t.id);
    }
    show_track();
}

void FrontEndFlow::show_track() {
    const int o = object("Track");
    if (track_ids_.empty()) {
        player_->set_text(o, u"-");
        return;
    }
    const std::u16string* name = language_.find(string_hash(track_name_label(track_id())));
    player_->set_text(o, name ? *name : u"?");
    // Streckenbilder TRACK_<id>_ICON (128 x 64, FrontB.lzc): Mitte = gewählte Strecke, daneben die Nachbarn.
    const int center = int(thumbs_.size()) / 2;
    const int count = int(track_ids_.size());
    for (int k = 0; k < int(thumbs_.size()); ++k) {
        const int idx = ((int(track_index_) + k - center) % count + count) % count;
        player_->set_texture(thumbs_[k], feng_hash("TRACK_" + std::to_string(track_ids_[idx]) + "_ICON"));
    }
}

void FrontEndFlow::on_accept(uint32_t object_hash) {
    switch (screen_) {
        case Screen::MainMenu:
            // Screen_MU_Main_PC::NotificationMessage 0x4b3240: QuickRace -> MU_QuickRaceModeSelect.fng.
            if (object_hash == kQuickRaceButton) show(Screen::ModeSelect);
            else log_line("Frontend: Knopf %08x hat noch kein Ziel", object_hash);
            break;
        case Screen::ModeSelect:
            for (const auto& [o, m] : mode_buttons_) {
                if (player_->package().objects[o].hash != object_hash) continue;
                mode_ = m;
                show(Screen::TrackSelect);
                return;
            }
            break;
        case Screen::TrackSelect:
            if (!track_ids_.empty()) {
                request_ = RaceRequest{mode_, track_id(), false};
                log_line("Frontend: Rennen Modus %d, Strecke %d", int(mode_), track_id());
            }
            break;
    }
}

void FrontEndFlow::handle_notifications() {
    for (const Notification& n : player_->take_notifications()) {
        if (n.message == message::Accept) {
            on_accept(n.object_hash);
            return;  // der Bildschirm kann gewechselt haben
        }
    }
}

void FrontEndFlow::press(MenuKey key) {
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
        case MenuKey::Left:
        case MenuKey::Right: {
            const int dx = key == MenuKey::Left ? -1 : key == MenuKey::Right ? 1 : 0;
            const int dy = key == MenuKey::Up ? -1 : key == MenuKey::Down ? 1 : 0;
            if (screen_ == Screen::TrackSelect) {
                if (track_ids_.empty()) break;
                const int step = (dx + dy) < 0 ? -1 : 1;
                track_index_ = (track_index_ + track_ids_.size() + size_t(step)) % track_ids_.size();
                show_track();
            } else if (player_->move_focus(dx, dy)) {
                on_focus_changed();
            }
            break;
        }
        case MenuKey::Accept: {
            const int focus = player_->focus();
            const Screen before = screen_;
            player_->accept();
            const std::vector<Notification> n = player_->take_notifications();
            bool handled = false;
            for (const Notification& x : n) {
                if (x.message == message::Accept && !handled) {
                    handled = true;
                    on_accept(x.object_hash);
                }
            }
            // Knöpfe ohne Accept-Antwort im Paket (Mode_N) und die Streckenwahl ohne Knopf: der
            // Bildschirmcode reagiert auf die Taste selbst (wie Screen_MU_QuickRaceModeSelect 0x4b7a94).
            if (!handled && screen_ == before) {
                if (focus >= 0) on_accept(player_->package().objects[focus].hash);
                else if (screen_ == Screen::TrackSelect) on_accept(0);
            }
            break;
        }
        case MenuKey::Back:
            // Zurück 0x911ab364: Modusauswahl -> Hauptmenü (0x4b7a94), Streckenwahl -> Modusauswahl.
            if (screen_ == Screen::ModeSelect) show(Screen::MainMenu);
            else if (screen_ == Screen::TrackSelect) show(Screen::ModeSelect);
            break;
    }
}

void FrontEndFlow::update(float dt_ms) {
    if (background_) background_->update(dt_ms);
    player_->update(dt_ms);
    handle_notifications();
}

std::optional<RaceRequest> FrontEndFlow::take_race_request() {
    std::optional<RaceRequest> r;
    r.swap(request_);
    return r;
}

}  // namespace nfsu::frontend
