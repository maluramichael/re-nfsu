#include "frontend/front_end_flow.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {

constexpr const char* kMainMenu = "MU_Main_PC.fng";
constexpr const char* kModeSelect = "MU_QuickRaceModeSelect.fng";
constexpr const char* kTrackSelect = "MU_QuickRaceTrackSelect.fng";
constexpr const char* kBrowserBack = "MU_HorizontalBrowserBack.fng";
constexpr const char* kCarSelect = "MU_QuickRaceCarSelect.fng";
constexpr const char* kTuning = "MU_PerformanceStats.fng";
constexpr const char* kGarageMain = "GarageMain.fng";
constexpr const char* kUgMenu = "MU_UG_UndergroundMenu.fng";
constexpr const char* kUgMap = "MU_UG_MapScreen.fng";
constexpr const char* kUgMapBack = "MU_TrackMapScroller.fng";  // unter der Karte (ctor 0x4c46a0)
constexpr const char* kUgBriefing = "MU_UG_EventBriefing.fng";  // 3D-Bühne der Garage: Name, Wertebalken (0x4af620)

// Upgrade_1..9 in MU_PerformanceStats.fng und ihr Pfad in UpgradeSpec (tuning.md Abschnitt 1: 0 Gewicht,
// 1 Fahrwerk, 2 Motor, 3 Turbo, 4 Nitro, 5 ECU, 6 Getriebe, 7 Reifen, 8 Bremsen). Spoiler und Bodeneffekt (9, 10)
// sind im Spiel optische Teile und hier nicht wählbar.
constexpr int kTuningPath[9] = {2, 6, 7, 5, 3, 8, 0, 1, 4};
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

FrontEndFlow::FrontEndFlow(std::vector<FengPackage> packages, LanguageTable language, std::vector<TrackInfo> tracks,
                           std::vector<MenuCar> cars)
    : packages_(std::move(packages)), language_(std::move(language)), tracks_(std::move(tracks)), cars_(std::move(cars)) {
    require(packages_, kMainMenu);
    require(packages_, kModeSelect);
    require(packages_, kTrackSelect);
    require(packages_, kBrowserBack);
    show(Screen::MainMenu);
}

FrontEndFlow FrontEndFlow::load(const std::string& data_dir, const std::string& language) {
    std::vector<FengPackage> pkgs = load_feng_packages(ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc")));
    LanguageTable lang = LanguageTable::load(ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin")));
    const ChunkFile globalb = ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN"));
    std::vector<TrackInfo> tracks = load_track_table(globalb);
    // Autos der Autowahl: alle Tuner (CarTypeInfo +0xc54 == 0) mit eigenem Ordner unter Cars/.
    std::vector<MenuCar> cars;
    const std::vector<CarTypeInfo> types = load_car_types(globalb);
    for (const CarTypeInfo& t : types)
        if (!t.is_traffic() && file_exists(path_join(path_join(path_join(data_dir, "Cars"), t.name), "GEOMETRY.BIN")))
            cars.push_back({t.name, t.maker.empty() ? t.name : t.maker + " " + t.name});
    FrontEndFlow flow(std::move(pkgs), std::move(lang), std::move(tracks), std::move(cars));
    // Startauto des Überspring-Pfads: Career::BuyCar(2) (0x4b3513..), CarTypeInfo-Index 2.
    if (types.size() > 2) flow.career_start_car_ = types[2].name;
    else if (!flow.cars_.empty()) flow.career_start_car_ = flow.cars_.front().name;
    return flow;
}

int FrontEndFlow::object(const char* name) const { return player_->package().find_object(feng_hash(name)); }

const std::string& FrontEndFlow::car() const {
    static const std::string none;
    return cars_.empty() ? none : cars_[car_index_].name;
}

void FrontEndFlow::show(Screen screen) {
    const char* name = screen == Screen::MainMenu      ? kMainMenu
                       : screen == Screen::ModeSelect  ? kModeSelect
                       : screen == Screen::TrackSelect ? kTrackSelect
                       : screen == Screen::CarSelect   ? kCarSelect
                       : screen == Screen::UgMenu      ? kUgMenu
                       : screen == Screen::UgMap       ? kUgMap
                       : screen == Screen::UgBriefing  ? kUgBriefing
                                                       : kTuning;
    background_.reset();
    if (screen == Screen::UgMap && find_package(packages_, kUgMapBack))
        background_ = std::make_unique<PackagePlayer>(require(packages_, kUgMapBack));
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
    else if (screen == Screen::TrackSelect) setup_track_select();
    else if (screen == Screen::CarSelect) setup_garage_back(), show_car();
    else if (screen == Screen::UgMenu) setup_ug_menu();
    else if (screen == Screen::UgMap) setup_ug_map();
    else if (screen == Screen::UgBriefing) setup_ug_briefing();
    else setup_garage_back(), show_tuning();
}

// ---- Karriere -------------------------------------------------------------------------------------------------

std::u16string FrontEndFlow::label(const std::string& name) const {
    if (const std::u16string* s = language_.find(string_hash(name))) return *s;
    return std::u16string(name.begin(), name.end());
}

void FrontEndFlow::set_text(const char* object_name, const std::u16string& text) {
    const int o = object(object_name);
    if (o >= 0) player_->set_text(o, text);
}

std::optional<CareerStart> FrontEndFlow::take_career_start() {
    std::optional<CareerStart> r = career_start_;
    career_start_.reset();
    return r;
}

bool FrontEndFlow::take_save_request() {
    const bool r = save_requested_;
    save_requested_ = false;
    return r;
}

void FrontEndFlow::open_underground_menu() {
    if (career_ && career_->active()) show(Screen::UgMenu);
}

uint32_t FrontEndFlow::map_event() const {
    if (!career_ || career_->open_events().empty()) return 0;
    return career_->open_events()[std::min(map_index_, career_->open_events().size() - 1)];
}

// GO UNDERGROUND (Screen_MU_Main_PC 0x4b3240, Pfad 0x4b3513..0x4b35c4): Event 0 gewonnen -> Knotenpunkt
// (Fortsetzen); sonst der Überspring-Pfad des Originals: Reset, Event 0 starten und gewinnen, Startauto kaufen,
// Knotenpunkt. Der Prolog (MU_UG_Explained, Filme, Event 0) kommt mit Meilenstein 4.
void FrontEndFlow::go_underground() {
    if (!career_) {
        log_line("Frontend: GO UNDERGROUND ohne Karrieredaten");
        return;
    }
    if (!career_->active() || career_->status(0) != EventStatus::Won) {
        career_->new_game(career_start_car_, 1);
        log_line("Frontend: neue Karriere (Überspring-Pfad), Auto %s, Bargeld %.0f", career_start_car_.c_str(),
                 career_->cash());
        save_requested_ = true;
    }
    show(Screen::UgMenu);
}

// Knotenpunkt 0x4eabc0: Bargeld in "cashola"; aktiv sind in Meilenstein 1 nur MapScreen und SAVE.
void FrontEndFlow::setup_ug_menu() {
    const std::string cash = "$" + std::to_string(int(career_ ? career_->cash() : 0));
    set_text("cashola", std::u16string(cash.begin(), cash.end()));
    player_->set_focus(object("MapScreen"));
}

// Karte 0x4c46a0: höchstens 12 offene Events (RefreshOpenEvents 0x5a2270), links/rechts blättern (0x4c4be0).
void FrontEndFlow::setup_ug_map() {
    if (career_) career_->refresh_open_events();
    if (career_ && map_index_ >= career_->open_events().size()) map_index_ = 0;
    show_map_event();
}

void FrontEndFlow::show_map_event() {
    const uint32_t id = map_event();
    const CareerEvent* e = career_ && id ? career_->event(id) : nullptr;
    if (!e) {
        set_text("EventName", u"");
        return;
    }
    // EventMap::ShowEventSummary 0x4c4c60: Titel EVENT_%d_TITLE, Modus-Text, Runden; Fortschritt 0x5a1da0.
    static const char* const kModeText[] = {"Circuit", "Drag", "Sprint", "Drift", "Time Trial", "Lap Knock Out"};
    std::u16string title = label("EVENT_" + std::to_string(id) + "_TITLE");
    const std::string mode = e->kind == 1 ? "Tournament" : e->mode < 6 ? kModeText[e->mode] : "";
    title += u"  (" + std::u16string(mode.begin(), mode.end()) + u")";
    set_text("EventName", title);
    const std::string laps = e->stages.empty() ? "" : std::to_string(int(e->stages[0].laps));
    set_text("LAPSNUMBER", std::u16string(laps.begin(), laps.end()));
    int won = 0, total = 0;
    for (const CareerEvent& x : career_->events())
        if (x.kind != 8) ++total, won += career_->status(x.id) == EventStatus::Won;
    const std::string pct = std::to_string(total ? won * 100 / total : 0) + "%";
    set_text("UNDERGROUND_PERCENTAGE_COMPLETE", std::u16string(pct.begin(), pct.end()));
    log_line("Frontend: Karte Event %u (%zu von %zu offen)", id, map_index_ + 1, career_->open_events().size());
}

// Briefing 0x4c5680: Titel, Beschreibung EVENT_%d_DESCRIPTION, drei Preisgelder; Auftraggeber noch ausgeblendet.
void FrontEndFlow::setup_ug_briefing() {
    const CareerEvent* e = career_ ? career_->event(briefing_event_) : nullptr;
    if (!e) return;
    const std::string id = std::to_string(briefing_event_);
    set_text("TrackName", label("EVENT_" + id + "_TITLE"));
    set_text("EventDescBlurb", label("EVENT_" + id + "_DESCRIPTION"));
    const char* const purse[3] = {"easy_purse", "medium_purse", "hard_purse"};
    for (int d = 0; d < 3; ++d) {
        const std::string s = "$" + std::to_string(int(e->purse[d]));
        set_text(purse[d], std::u16string(s.begin(), s.end()));
    }
    hide_named("MessengerBlurb");
    player_->set_focus(object("MEDIUM"));
}

// GarageMain.fng als Hintergrund: Name des Autos in PlayerName_P1; Bank, Ruf und Stil gehören zur Karriere.
void FrontEndFlow::setup_garage_back() {
    const FengPackage* garage = find_package(packages_, kGarageMain);
    if (!garage) return;
    background_ = std::make_unique<PackagePlayer>(*garage);
    for (const char* n : {"cashola", "Rep_X5", "Rep_X4", "Rep_X3", "Rep_X2", "Rep_X1", "INCOMING_TEXT", "Style_P1",
                          "LoadingVinyl"})
        background_->set_visible(background_->package().find_object(feng_hash(n)), false);
}

void FrontEndFlow::show_car() {
    if (screen_ == Screen::CarSelect) {
        // Hinweise der Demo-Fassung und der Hilfe-Knopf bleiben aus.
        // Vorschaureihe (car_thumb), Markenlogo und Schloss setzt das Spiel je Auto; Bilder dafür sind nicht
        // zugeordnet, deshalb hier aus.
        for (const char* n : {"DemoDiscPrompt", "HelpIcon", "font_arial", "car_thumb", "SecondaryCarLogo", "LockedIcon",
                              "locked_icon", "gradient32x3", "bla bla"})
            hide_named(n);
    }
    if (!background_ || cars_.empty()) return;
    const std::string& label = cars_[car_index_].label;
    background_->set_text(background_->package().find_object(feng_hash("PlayerName_P1")),
                          std::u16string(label.begin(), label.end()));
}

// MU_PerformanceStats.fng: je Zeile der Pfadname aus dem Paket plus die Stufe; die gewählte Zeile ist gelb.
void FrontEndFlow::show_tuning() {
    for (const char* n : {"INSTALLED", "OWNED", "NOT_OWNED"}) hide_named(n);
    for (int i = 0; i < 9; ++i) {
        const int o = object(("Upgrade_" + std::to_string(i + 1)).c_str());
        if (o < 0) continue;
        if (!tuning_labels_ready_)
            tuning_labels_[size_t(i)] = object_text(player_->package().objects[size_t(o)], player_->state(size_t(o)), &language_);
        const int level = levels_[size_t(kTuningPath[i])];
        player_->set_text(o, (i == tuning_row_ ? u"> " : u"") + tuning_labels_[size_t(i)]);
        // Stufenfelder Upgrade_<Stufe>_<Zeile> (0 = S, 4 = U für Junkman): nur das der eingebauten Stufe zeigen.
        for (int l = 0; l <= 4; ++l)
            player_->set_visible(object(("Upgrade_" + std::to_string(l) + "_" + std::to_string(i + 1)).c_str()), l == level);
    }
    tuning_labels_ready_ = true;
    show_car();
}

void FrontEndFlow::change_level(int step) {
    int& l = levels_[size_t(kTuningPath[tuning_row_])];
    l = std::clamp(l + step, 0, 3);
    show_tuning();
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
            // Screen_MU_Main_PC::NotificationMessage 0x4b3240: QuickRace -> MU_QuickRaceModeSelect.fng,
            // UndergroundMode -> Karriere.
            if (object_hash == kQuickRaceButton) show(Screen::ModeSelect);
            else if (object_hash == feng_hash("UndergroundMode")) go_underground();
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
                if (cars_.empty()) {
                    request_ = RaceRequest{mode_, track_id(), false, "", levels_};
                    log_line("Frontend: Rennen Modus %d, Strecke %d", int(mode_), track_id());
                } else {
                    show(Screen::CarSelect);
                }
            }
            break;
        case Screen::UgMenu:
            if (object_hash == feng_hash("MapScreen")) show(Screen::UgMap);
            else if (object_hash == feng_hash("SAVE")) save_requested_ = true, log_line("Frontend: Karriere speichern");
            else log_line("Frontend: Knotenpunkt-Knopf %08x kommt mit späteren Meilensteinen", object_hash);
            break;
        case Screen::UgMap:
            if (map_event()) {
                briefing_event_ = map_event();
                show(Screen::UgBriefing);
            }
            break;
        case Screen::UgBriefing:
            if (object_hash == feng_hash("DECLINE")) {
                show(Screen::UgMap);
            } else {
                const int d = object_hash == feng_hash("EASY") ? 0 : object_hash == feng_hash("HARD") ? 2
                              : object_hash == feng_hash("MEDIUM") ? 1 : -1;
                if (d < 0) break;
                career_start_ = CareerStart{briefing_event_, d};
                log_line("Frontend: Karriere Event %u, Schwierigkeit %d", briefing_event_, d);
            }
            break;
        case Screen::CarSelect:
        case Screen::Tuning:
            request_ = RaceRequest{mode_, track_id(), false, car(), levels_};
            log_line("Frontend: Rennen Modus %d, Strecke %d, Auto %s", int(mode_), track_id(), car().c_str());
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
            if (screen_ == Screen::CarSelect) {
                if (cars_.empty() || dx == 0) break;
                car_index_ = (car_index_ + cars_.size() + size_t(dx < 0 ? -1 : 1)) % cars_.size();
                show_car();
            } else if (screen_ == Screen::Tuning) {
                if (dy != 0) tuning_row_ = (tuning_row_ + 9 + dy) % 9, show_tuning();
                else change_level(dx);
            } else if (screen_ == Screen::UgMap) {
                const size_t n = career_ ? career_->open_events().size() : 0;
                if (n == 0 || (dx + dy) == 0) break;
                map_index_ = (map_index_ + n + size_t((dx + dy) < 0 ? -1 : 1)) % n;
                show_map_event();
            } else if (screen_ == Screen::TrackSelect) {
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
                if (screen_ == Screen::CarSelect || screen_ == Screen::Tuning || screen_ == Screen::UgMap) on_accept(0);
                else if (focus >= 0) on_accept(player_->package().objects[focus].hash);
                else if (screen_ == Screen::TrackSelect) on_accept(0);
            }
            break;
        }
        case MenuKey::Back:
            // Zurück 0x911ab364: Modusauswahl -> Hauptmenü (0x4b7a94), Streckenwahl -> Modusauswahl.
            if (screen_ == Screen::ModeSelect) show(Screen::MainMenu);
            else if (screen_ == Screen::TrackSelect) show(Screen::ModeSelect);
            else if (screen_ == Screen::CarSelect) show(Screen::TrackSelect);
            else if (screen_ == Screen::Tuning) show(Screen::CarSelect);
            else if (screen_ == Screen::UgMenu) show(Screen::MainMenu);
            else if (screen_ == Screen::UgMap) show(Screen::UgMenu);
            else if (screen_ == Screen::UgBriefing) show(Screen::UgMap);
            break;
        case MenuKey::Customize:
            if (screen_ == Screen::CarSelect) show(Screen::Tuning);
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
