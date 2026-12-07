#include "frontend/front_end_flow.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"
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
constexpr const char* kDialog = "GenericOKDialogMedium.fng";
constexpr const char* kUgBriefing = "MU_UG_EventBriefing.fng";  // 3D-Bühne der Garage: Name, Wertebalken (0x4af620)
constexpr const char* kRideSelect = "MU_MainMenuCarCustomize.fng";

constexpr uint32_t kQuickRaceButton = 0xde511657;  // Objekt "QuickRace" in MU_Main_PC (frontend_menu.md)

// Die sechs Knöpfe des Hauptmenüs mit ihrer Beschreibung (Screen_MU_Main_PC 0x4b31b0).
struct MainEntry {
    const char* object;
    uint32_t description;
};
constexpr MainEntry kMainEntries[] = {
    {"UndergroundMode", 0x17f9deae}, {"QuickRace", 0x531c0cb9}, {"STATISTICS", 0x76421903},
    {"Customize", 0x1e01ba04},       {"Options", 0x5522ff4d},   {"Online", 0x38b97386},
};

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
    : packages_(std::move(packages)),
      language_(std::move(language)),
      tracks_(std::move(tracks)),
      cars_(std::move(cars)) {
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
    flow.garage_.set_data(std::make_shared<CarPartDatabase>(CarPartDatabase::load(globalb)), types);
    // Startauto des Überspring-Pfads: Career::BuyCar(2) (0x4b3513..), CarTypeInfo-Index 2.
    if (int(types.size()) > kCareerStartCar)
        flow.career_start_car_ = types[kCareerStartCar].name, flow.career_start_price_ = types[kCareerStartCar].price;
    else if (!flow.cars_.empty())
        flow.career_start_car_ = flow.cars_.front().name;
    return flow;
}

int FrontEndFlow::object(const char* name) const {
    return find_named(*player_, name);
}

const std::string& FrontEndFlow::car() const {
    static const std::string none;
    return cars_.empty() ? none : cars_[car_index_].name;
}

std::string FrontEndFlow::shown_car() const {
    const Career* c = career_.career();
    if (screen_ == Screen::Garage) return garage_.car();
    if (shows_car()) return car();
    return c && c->active() && is_career_screen(screen_) ? c->car() : std::string();
}

CarPartChoices FrontEndFlow::shown_parts() const {
    const Career* c = career_.career();
    if (screen_ == Screen::Garage) return garage_.preview();
    if (!c) return {};
    if (shows_car()) {
        const auto ride = c->garage().rides.find(car());
        return ride != c->garage().rides.end() ? ride->second : CarPartChoices();
    }
    return is_career_screen(screen_) ? c->garage().career : CarPartChoices();
}

void FrontEndFlow::open_garage(const std::string& car, bool career_mode) {
    Career* c = career_.career();
    garage_career_ = career_mode;
    if (c && garage_.open(*c, car, career_mode))
        show(Screen::Garage);
    else
        log_line("Frontend: keine Garage für '%s'", car.c_str());
}

void FrontEndFlow::garage_result(GarageScreens::Result result) {
    switch (result) {
        case GarageScreens::Result::Performance:
            show(Screen::UgShop);
            break;
        case GarageScreens::Result::Leave:
            show(garage_career_ ? Screen::UgMenu : Screen::RideSelect);
            break;
        case GarageScreens::Result::Changed:
            show(Screen::Garage);
            break;
        case GarageScreens::Result::Stay: {
            garage_.show(*player_, middle_.get(), background_.get(), language_);
            const std::optional<GarageScreens::Dialog> d = garage_.take_dialog();
            if (d) open_dialog(d->message, d->question);
            break;
        }
    }
}

void FrontEndFlow::show(Screen screen) {
    const char* name = screen == Screen::MainMenu      ? kMainMenu
                       : screen == Screen::ModeSelect  ? kModeSelect
                       : screen == Screen::TrackSelect ? kTrackSelect
                       : screen == Screen::CarSelect   ? kCarSelect
                       : screen == Screen::UgMenu      ? kUgMenu
                       : screen == Screen::UgMap       ? kUgMap
                       : screen == Screen::UgBriefing  ? kUgBriefing
                       : screen == Screen::UgShop      ? kTuning
                       : screen == Screen::RideSelect  ? kRideSelect
                       : screen == Screen::Garage      ? garage_.package()
                                                       : kTuning;
    if (is_options_screen(screen)) name = options_.package(screen);
    const Screen from = screen_;
    background_.reset();
    middle_.reset();
    dialog_.reset();
    if (screen == Screen::UgMap && find_package(packages_, kUgMapBack)) {
        background_ = std::make_unique<PackagePlayer>(require(packages_, kUgMapBack));
        // Platzhalter "Difficulty: Extreme" gehören zur Streckenwahl.
        for (const char* n : {"Difficulty", "Level"}) hide_prefixed(*background_, n);
        hide_track_map(*background_);
    }
    if (screen == Screen::TrackSelect) {
        background_ = std::make_unique<PackagePlayer>(require(packages_, kBrowserBack));
        // "S"-Marke (Upgrade_Level_Stock.tga) gehört zum Teile-Browser der Garage; welche Seite sie zeigt,
        // steuert Screen_MU_HorizontalBrowserBack::SetPageState 0x4f9b70 (nicht gelesen). Hier aus.
        background_->set_visible(background_->package().find_object(feng_hash("UpgradeLevelIcon")), false);
    }
    player_ = std::make_unique<PackagePlayer>(require(packages_, name));
    screen_ = screen;
    log_line("Frontend: %s", name);
    if (screen == Screen::MainMenu) {
        player_->set_focus(is_options_screen(from) ? object("Options")
                                                   : player_->package().find_object(kQuickRaceButton));
        show_main_description();
    } else if (is_options_screen(screen))
        options_.setup(screen, *player_, language_);
    else if (screen == Screen::ModeSelect)
        setup_mode_select();
    else if (screen == Screen::TrackSelect)
        setup_track_select();
    else if (screen == Screen::CarSelect || screen == Screen::RideSelect)
        setup_garage_back(), show_car();
    else if (screen == Screen::Garage) {
        setup_garage_back();
        // Leiste unter jeder Garagenseite außer der Lackwahl, die ihre eigene mitbringt (0x504be0, 0x505780).
        const FengPackage* bar = find_package(packages_, kBrowserBack);
        if (bar && std::string(name) != "PC_ColorPicker.fng") middle_ = std::make_unique<PackagePlayer>(*bar);
        garage_.show(*player_, middle_.get(), background_.get(), language_);
    } else if (is_career_screen(screen)) {
        if (screen == Screen::UgShop) setup_garage_back();
        career_.setup(screen, *player_, background_.get(), language_);
        show_map_track();
        open_career_dialog();
    } else
        setup_garage_back(), show_tuning();
}

// Schnellrennen: Autos und Strecken, die ein Karriere-Event als Belohnung nennt, sind bis zu dessen Sieg gesperrt
// (IsCarUnlocked 0x5a1630, IsTrackUnlocked 0x5a16f0). Ohne begonnene Karriere ist alles frei (im Original gibt es
// immer ein Profil; die Engine hat noch keins).
bool FrontEndFlow::car_locked() const {
    const Career* c = career_.career();
    return c && c->active() && !cars_.empty() && !c->car_unlocked(string_hash(car()));
}

bool FrontEndFlow::track_locked() const {
    const Career* c = career_.career();
    return c && c->active() && !track_ids_.empty() && !c->track_unlocked(track_id(), 0);
}

void FrontEndFlow::show_main_description() {
    if (screen_ != Screen::MainMenu || player_->focus() < 0) return;
    const int text = object("Description");
    if (text < 0) return;
    for (const MainEntry& e : kMainEntries) {
        if (player_->package().objects[size_t(player_->focus())].hash != feng_hash(e.object)) continue;
        player_->set_label(text, e.description);
        player_->run_script(text, feng_hash("FadeIn"));
    }
}

void FrontEndFlow::press_options(MenuKey key) {
    if (const auto next = options_.press(screen_, key, *player_, language_))
        show(*next);
    else if (const std::optional<uint32_t> message = options_.take_dialog())
        open_dialog(*message, false);
}

void FrontEndFlow::open_career_dialog() {
    if (const std::optional<uint32_t> message = career_.take_dialog()) open_dialog(*message, false);
}

// GenericOKDialogMedium.fng: message 0 lässt den Pakettext "Install this part now?" stehen; als Frage bleibt der
// Knopf "YES" (Rücktaste = nein), sonst heißt er "OK".
void FrontEndFlow::open_dialog(uint32_t message, bool question) {
    const FengPackage* p = find_package(packages_, kDialog);
    if (!p) return;
    dialog_ = std::make_unique<PackagePlayer>(*p);
    sounds_.push_back(UiSound::Dialog);
    const int text = find_named(*dialog_, "message_blurb");
    if (text >= 0 && message) dialog_->set_label(text, message);
    const int button = find_named(*dialog_, "button1");
    if (button >= 0 && !question) dialog_->set_label(button, string_hash("OK"));
    dialog_->set_focus(button);
}

// Karte der Strecke des gewählten Events (erste Etappe, Event +0x78; 0x4c4c8a..0x4c4c98).
void FrontEndFlow::show_map_track() {
    if (screen_ != Screen::UgMap || !background_ || !career_.career()) return;
    const CareerEvent* e = career_.career()->event(career_.map_event());
    if (!e || e->stages.empty()) return;
    const int id = e->stages[0].track;
    for (const TrackInfo& t : tracks_)
        if (t.id == id) show_track_map(*background_, id, t.allows(RaceMode::Sprint));
}

void FrontEndFlow::open_underground_menu() {
    garage_.close();
    if (career_.career() && career_.career()->active()) show(Screen::UgMenu);
}

// GarageMain.fng als Hintergrund: Name des Autos in PlayerName_P1; Bank, Ruf und Stil gehören zur Karriere.
void FrontEndFlow::setup_garage_back() {
    const FengPackage* garage = find_package(packages_, kGarageMain);
    if (!garage) return;
    background_ = std::make_unique<PackagePlayer>(*garage);
    for (const char* n :
         {"cashola", "Rep_X5", "Rep_X4", "Rep_X3", "Rep_X2", "Rep_X1", "INCOMING_TEXT", "Style_P1", "LoadingVinyl"})
        background_->set_visible(background_->package().find_object(feng_hash(n)), false);
}

void FrontEndFlow::show_car() {
    if (screen_ == Screen::RideSelect) {
        for (const char* n : {"HelpIcon", "font_arial", "SecondaryCarLogo", "car_thumb", "LockedIcon", "locked_icon"})
            hide_prefixed(*player_, n);
        for (const char* n : {"LockedIcon", "locked_icon"}) show_named(*player_, n, car_locked());
    }
    if (screen_ == Screen::CarSelect) {
        // Hinweise der Demo-Fassung und der Hilfe-Knopf bleiben aus.
        // Vorschaureihe (car_thumb), Markenlogo und Schloss setzt das Spiel je Auto; Bilder dafür sind nicht
        // zugeordnet, deshalb hier aus.
        for (const char* n : {"DemoDiscPrompt", "HelpIcon", "font_arial", "car_thumb", "SecondaryCarLogo", "LockedIcon",
                              "locked_icon", "gradient32x3", "bla bla"})
            hide_prefixed(*player_, n);
        for (const char* n : {"LockedIcon", "locked_icon"}) show_named(*player_, n, car_locked());
    }
    if (!background_ || cars_.empty()) return;
    const std::string& label = cars_[car_index_].label;
    background_->set_text(background_->package().find_object(feng_hash("PlayerName_P1")),
                          std::u16string(label.begin(), label.end()));
}

// MU_PerformanceStats.fng: je Zeile der Pfadname aus dem Paket plus die Stufe; die gewählte Zeile ist gelb.
void FrontEndFlow::show_tuning() {
    for (const char* n : {"INSTALLED", "OWNED", "NOT_OWNED"}) hide_prefixed(*player_, n);
    for (int i = 0; i < 9; ++i) {
        const int o = object(("Upgrade_" + std::to_string(i + 1)).c_str());
        if (o < 0) continue;
        if (!tuning_labels_ready_)
            tuning_labels_[size_t(i)] =
                object_text(player_->package().objects[size_t(o)], player_->state(size_t(o)), &language_);
        const int level = levels_[size_t(kTuningPath[i])];
        player_->set_text(o, (i == tuning_row_ ? u"> " : u"") + tuning_labels_[size_t(i)]);
        // Stufenfelder Upgrade_<Stufe>_<Zeile> (0 = S, 4 = U für Junkman): nur das der eingebauten Stufe zeigen.
        for (int l = 0; l <= 4; ++l)
            player_->set_visible(object(("Upgrade_" + std::to_string(l) + "_" + std::to_string(i + 1)).c_str()),
                                 l == level);
    }
    tuning_labels_ready_ = true;
    show_car();
}

void FrontEndFlow::change_level(int step) {
    int& l = levels_[size_t(kTuningPath[tuning_row_])];
    l = std::clamp(l + step, 0, 3);
    show_tuning();
}

void FrontEndFlow::setup_mode_select() {
    // Kopfzeile "SPLIT-SCREEN" gilt nur für zwei Spieler ([0x777b4c] == 4, Caliko06 names_frontend.tsv).
    hide_prefixed(*player_, "splitscreenheader");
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
    show_main_description();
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
    for (const char* name : {"ControllerMessage", "LockedIcon", "Track_Reverse", "SplitScreen",
                             "MultiTrackSelect_Group", "Difficulty", "Level"})
        hide_prefixed(*player_, name);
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
    show_named(*player_, "LockedIcon", track_locked());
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
            if (object_hash == kQuickRaceButton)
                show(Screen::ModeSelect);
            else if (object_hash == feng_hash("UndergroundMode")) {
                if (const auto next = career_.enter(career_start_car_, career_start_price_)) show(*next);
            } else if (object_hash == feng_hash("Options")) {
                options_.reset();
                show(Screen::Options);
            } else if (object_hash == feng_hash("Online"))
                // Das Spiel ginge zu MU_Online_NetworkLogin.fng; die Server gibt es nicht mehr.
                open_dialog(kServerDownText, false);
            else if (object_hash == feng_hash("Customize") && career_.career() && !cars_.empty())
                show(Screen::RideSelect);
            else
                // STATISTICS (MU_UG_StatsScreen.fng, Profilzähler fehlen) ist nicht gebaut; CUSTOMIZE RIDE braucht
                // die Karrieredaten.
                open_dialog(kFeatureDisabledText, false);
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
            if (!track_ids_.empty() && !track_locked()) {
                if (cars_.empty()) {
                    request_ = RaceRequest{mode_, track_id(), false, "", levels_};
                    log_line("Frontend: Rennen Modus %d, Strecke %d", int(mode_), track_id());
                } else {
                    show(Screen::CarSelect);
                }
            }
            break;
        case Screen::UgMenu:
        case Screen::UgMap:
        case Screen::UgBriefing:
        case Screen::UgShop:
            if (screen_ == Screen::UgMenu && object_hash == feng_hash("CUSTOMIZE")) {
                // Garage der Karriere (0x504990(1, "MU_Garage.fng"), Caliko06 garage.md Abschnitt 1).
                if (career_.career()) open_garage(career_.career()->car(), true);
            } else if (const auto next = career_.accept(screen_, object_hash))
                show(*next);
            else if (screen_ == Screen::UgShop)
                career_.move(screen_, 0, 0, *player_, background_.get(), language_);
            else
                open_career_dialog();
            break;
        case Screen::RideSelect:
            if (!car_locked()) open_garage(car(), false);
            break;
        case Screen::Garage:
            garage_result(garage_.accept());
            break;
        case Screen::CarSelect:
        case Screen::Tuning:
            if (car_locked()) break;
            request_ = RaceRequest{mode_, track_id(), false, car(), levels_, shown_parts()};
            log_line("Frontend: Rennen Modus %d, Strecke %d, Auto %s", int(mode_), track_id(), car().c_str());
            break;
        case Screen::Options:
        case Screen::OptionsList:
        case Screen::OptionsControls:
            break;  // eigene Tasten (press_options)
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
    // Der Ton gehört zur Taste (FEScreenSound 0x4cd180); wo die Taste nichts tut, bleibt es still.
    const bool arrow = key == MenuKey::Up || key == MenuKey::Down || key == MenuKey::Left || key == MenuKey::Right;
    static_assert(int(MenuKey::Up) == int(UiSound::Up) && int(MenuKey::Down) == int(UiSound::Down) &&
                      int(MenuKey::Left) == int(UiSound::Left) && int(MenuKey::Right) == int(UiSound::Right),
                  "MenuKey und UiSound zählen die Pfeile gleich");
    if (arrow && !dialog_)
        sounds_.push_back(static_cast<UiSound>(key));
    else if (key == MenuKey::Accept || (key == MenuKey::Customize && screen_ == Screen::CarSelect && !dialog_))
        sounds_.push_back(UiSound::Select);
    else if (key == MenuKey::Back && (dialog_ || screen_ != Screen::MainMenu))
        sounds_.push_back(UiSound::Back);
    if (dialog_) {
        if (key == MenuKey::Accept || key == MenuKey::Back) {
            dialog_.reset();
            if (screen_ == Screen::Garage) {
                garage_.answer(key == MenuKey::Accept);
                garage_result(GarageScreens::Result::Stay);
            }
        }
        return;
    }
    if (is_options_screen(screen_)) {
        press_options(key);
        return;
    }
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
        case MenuKey::Left:
        case MenuKey::Right: {
            const int dx = key == MenuKey::Left ? -1 : key == MenuKey::Right ? 1 : 0;
            const int dy = key == MenuKey::Up ? -1 : key == MenuKey::Down ? 1 : 0;
            if (screen_ == Screen::Garage) {
                garage_.move(dx, dy);
                garage_result(GarageScreens::Result::Stay);
            } else if (screen_ == Screen::CarSelect || screen_ == Screen::RideSelect) {
                if (cars_.empty() || dx == 0) break;
                car_index_ = (car_index_ + cars_.size() + size_t(dx < 0 ? -1 : 1)) % cars_.size();
                show_car();
            } else if (screen_ == Screen::Tuning) {
                if (dy != 0)
                    tuning_row_ = (tuning_row_ + 9 + dy) % 9, show_tuning();
                else
                    change_level(dx);
            } else if (screen_ == Screen::UgMap || screen_ == Screen::UgShop) {
                career_.move(screen_, dx, dy, *player_, background_.get(), language_);
                show_map_track();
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
                if (screen_ == Screen::CarSelect || screen_ == Screen::Tuning || screen_ == Screen::UgMap ||
                    screen_ == Screen::UgShop || screen_ == Screen::RideSelect || screen_ == Screen::Garage)
                    on_accept(0);
                else if (focus >= 0)
                    on_accept(player_->package().objects[focus].hash);
                else if (screen_ == Screen::TrackSelect)
                    on_accept(0);
            }
            break;
        }
        case MenuKey::Back:
            // Zurück 0x911ab364: Modusauswahl -> Hauptmenü (0x4b7a94), Streckenwahl -> Modusauswahl.
            if (screen_ == Screen::ModeSelect)
                show(Screen::MainMenu);
            else if (screen_ == Screen::TrackSelect)
                show(Screen::ModeSelect);
            else if (screen_ == Screen::CarSelect)
                show(Screen::TrackSelect);
            else if (screen_ == Screen::Tuning)
                show(Screen::CarSelect);
            else if (screen_ == Screen::Garage)
                garage_result(garage_.back());
            else if (screen_ == Screen::RideSelect)
                show(Screen::MainMenu);
            else if (screen_ == Screen::UgShop && garage_.is_open())
                career_.back(screen_), show(Screen::Garage);  // back() merkt sich das Speichern
            else if (is_career_screen(screen_))
                show(career_.back(screen_));
            break;
        case MenuKey::Customize:
            if (screen_ == Screen::CarSelect) show(Screen::Tuning);
            if (screen_ == Screen::Garage) {
                garage_.extra();
                garage_result(GarageScreens::Result::Stay);
            }
            break;
    }
}

void FrontEndFlow::update(float dt_ms) {
    if (background_) background_->update(dt_ms);
    if (middle_) middle_->update(dt_ms);
    if (dialog_) dialog_->update(dt_ms);
    player_->update(dt_ms);
    handle_notifications();
}

std::optional<RaceRequest> FrontEndFlow::take_race_request() {
    std::optional<RaceRequest> r;
    r.swap(request_);
    return r;
}

}  // namespace nfsu::frontend
