#include "frontend/front_end_flow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <stdexcept>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/language.h"
#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"
#include "game/career.h"
#include "game/magazine_cover.h"
#include "game/magazines.h"

namespace nfsu::frontend {
namespace {

constexpr const char* kMainMenu = "MU_Main_PC.fng";
constexpr const char* kModeSelect = "MU_QuickRaceModeSelect.fng";
constexpr const char* kTrackSelect = "MU_QuickRaceTrackSelect.fng";
constexpr const char* kBrowserBack = "MU_HorizontalBrowserBack.fng";
constexpr const char* kRaceOptions = "MU_QuickRaceOptions_PC.fng";
constexpr const char* kCarSelect = "MU_QuickRaceCarSelect.fng";
constexpr const char* kTuning = "MU_PerformanceStats.fng";
constexpr const char* kPartBrand = "MU_GaragePerformanceBrand.fng";
constexpr const char* kGarageMain = "GarageMain.fng";
constexpr const char* kUgMenu = "MU_UG_UndergroundMenu.fng";
constexpr const char* kUgMap = "MU_UG_MapScreen.fng";
constexpr const char* kUgMapBack = "MU_TrackMapScroller.fng";  // unter der Karte (ctor 0x4c46a0)
constexpr const char* kDialog = "GenericOKDialogMedium.fng";
constexpr const char* kUgBriefing = "MU_UG_EventBriefing.fng";  // 3D-Bühne der Garage: Name, Wertebalken (0x4af620)
constexpr const char* kRideSelect = "MU_MainMenuCarCustomize.fng";
constexpr const char* kProfile = "MU_UG_NewOrLoad_PC2.fng";
constexpr const char* kCredits = "Credits.fng";
constexpr const char* kUgRank = "MU_UG_RankScreen.fng";
constexpr const char* kUgStats = "MU_UG_StatsScreen.fng";
constexpr uint32_t kHotOffThePressLabel = 0x731eeb7b;  // "Hot off the press!" (0x4c90c4)
constexpr const char* kMagazineGiveth = "MU_UG_MagazineGiveth.fng";
constexpr const char* kUgMagazines = "MU_UG_MagazineScreen.fng";
constexpr const char* kCover = "DummyMagazine.fng";
constexpr const char* kCoverBack = "DummyMagazineBack.fng";  // hinter dem Auto (0x4f5e90)
constexpr const char* kUgExplained = "MU_UG_Explained.fng";
constexpr const char* kChooseCar = "MU_UG_ChooseCareerCar.fng";
constexpr const char* kLoadSave = "PC_LoadSave.fng";
constexpr const char* kMenubar = "PC_menubar.fng";
// Die Fenster des Originals für Rückfragen und Meldungen, aus Global/GLOBALB.BUN.
constexpr const char* kQuestion = "GenericDialog.fng";
constexpr const char* kNotice = "GenericOKDialog.fng";

constexpr uint32_t kOkLabel = 0x639;              // "OK"
constexpr uint32_t kContinueLabel = 0xde02cf84;   // "CONTINUE"
constexpr uint32_t kDeleteQuestion = 0x2c8ec31d;  // "Are you sure you want to delete^the profile named %s?"
constexpr uint32_t kLogOutQuestion = 0xea9cda09;  // "Warning! This will log you out of the game! ..."
constexpr uint32_t kQuitQuestion = 0xfd61c7e0;    // "QUIT TO WINDOWS ?"
constexpr uint32_t kRewardQuestion = 0x9da49222;  // "Would you like to choose this part?"
constexpr const char* kGarageMovie = "04_GUM_S";  // 0x4e8180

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
// 0x758ad2, 0x7589de, 0x7589fe, hier QuickRaceOptions::unlocked). A new profile has all of them open. The last entry
// is not in the list of the original, it is the setting multi_track.
struct ModeEntry {
    RaceMode mode;
    uint32_t label;
    uint32_t description;
};
constexpr ModeEntry kModes[] = {
    {RaceMode::Circuit, 0xd14b7fcd, 0xf167c5b0},        // QUICKRACE_MODE_CIRCUIT, DESC_CIRCUIT
    {RaceMode::Sprint, 0x817e429a, 0x4467d81d},         // QUICKRACE_MODE_SPRINT, DESC_SPRINT
    {RaceMode::Drag, 0x8d9a96d8, 0x330aef9b},           // QUICKRACE_MODE_DRAG, MODE_RACE_DRAG-Text
    {RaceMode::Drift, 0x40ed9413, 0x94690536},          // QUICKRACE_MODE_DRIFT, DESC_DRIFT
    {RaceMode::LapKnockout, 0x7019fb10, 0x33039093},    // QUICKRACE_MODE_LAP_KO
    {RaceMode::FreeRun, 0xcc4e72b1, 0x79c8e073},        // QUICKRACE_MODE_FREERUN, DESC_FREE_RUN
    {RaceMode::SeveralTracks, 0xcda558a7, 0x6e93f7aa},  // QUICKRACE_MODE_TOURNAMENT, DESC_TOURNAMENT
};
constexpr int kModeSlots = 7;  // Mode_1 .. Mode_7 im Paket
// Two players (the texts and the header object are left over in the PC files): the modes the original code keeps for
// them (0x4b783f and 0x4b793f skip lap knockout and free run).
constexpr uint32_t kSplitScreenLabel = 0xc9794da1;  // "SPLIT-SCREEN"
constexpr uint32_t kSplitCircuitText = 0x644a0367;  // "Head to head lap racing"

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
    require(packages_, kRaceOptions);
    chyron_ = SongChyron(find_package(packages_, "Chyron.fng"));
    show(Screen::MainMenu);
}

FrontEndFlow FrontEndFlow::load(const std::string& data_dir, const std::string& language) {
    const ChunkFile frontb = ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc"));
    std::vector<FengPackage> pkgs = load_feng_packages(frontb);
    LanguageTable lang = LanguageTable::load(ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin")));
    const ChunkFile globalb = ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN"));
    for (FengPackage& p : load_feng_packages(globalb))
        if (!find_package(pkgs, p.name)) pkgs.push_back(std::move(p));
    std::vector<TrackInfo> tracks = load_track_table(globalb);
    const std::vector<CarTypeInfo> types = load_car_types(globalb);
    auto ratings = std::make_shared<const CarRatings>(CarRatings::load(globalb));
    std::vector<StyleReward> rewards = load_style_rewards(globalb);
    std::vector<MenuCar> cars = menu_cars(data_dir, types, *ratings);
    std::vector<MenuCar> ready_made = ready_made_cars(cars, load_car_presets(frontb), rewards);
    std::move(ready_made.begin(), ready_made.end(), std::back_inserter(cars));
    FrontEndFlow flow(std::move(pkgs), std::move(lang), std::move(tracks), std::move(cars));
    if (const GameLanguage* l = find_language(language)) flow.time_style_ = l->time_style;
    flow.decimal_comma_ = language != "English" && language != "Korean";
    flow.roster_ = CharacterRoster::load(frontb);
    flow.career_.set_part_packages(load_part_packages(frontb));
    flow.covers_ = std::make_shared<const MagazineCoverData>(load_magazine_cover_data(globalb));
    std::array<uint32_t, kMagazineSlots> icons{};
    for (int slot = 0; slot < kMagazineSlots; ++slot) icons[size_t(slot)] = magazine_icon_texture(*flow.covers_, slot);
    flow.magazines_.set_icons(icons);
    flow.garage_.set_data(std::make_shared<CarPartDatabase>(CarPartDatabase::load(globalb)), types, std::move(rewards));
    flow.ratings_ = std::move(ratings);
    flow.garage_.set_ratings(flow.ratings_);
    flow.options_.find_trailers(path_join(data_dir, "Movies"));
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
    if (screen_ == Screen::UgCover) return cover_.car;
    if (screen_ == Screen::UgReward) return c ? c->car() : std::string();
    if (shows_car()) return car();
    return c && c->active() && is_career_screen(screen_) ? c->car() : std::string();
}

CarPartChoices FrontEndFlow::shown_parts() const {
    const Career* c = career_.career();
    if (screen_ == Screen::Garage) return garage_.preview();
    if (screen_ == Screen::UgCover) return cover_.parts;
    if (screen_ == Screen::UgReward) return reward_.preview();
    if (screen_ == Screen::UgChooseCar) return {};  // a new career starts without parts (0x4c4230)
    if (shows_car()) return ride_parts();
    return c && is_career_screen(screen_) ? c->garage().career : CarPartChoices();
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
        case GarageScreens::Result::Refused:
            sounds_.back() = UiSound::Refused;  // instead of the sound of the key
            break;
        case GarageScreens::Result::Stay: {
            garage_.show(*player_, middle_.get(), background_.get(), language_);
            const std::optional<GarageScreens::Dialog> d = garage_.take_dialog();
            if (d && d->first) {
                open_question(Question::Garage, text_of(d->message));
                if (dialog_) {
                    dialog_->set_label(find_named(*dialog_, "button1"), d->first);
                    dialog_->set_label(find_named(*dialog_, "button2"), d->second);
                    dialog_->set_focus(find_named(*dialog_, "button1"));
                }
            } else if (d) {
                open_dialog(d->message, d->question);
            }
            break;
        }
    }
}

void FrontEndFlow::show(Screen screen) {
    // A unique part comes before everything else after a race (0x4ab670).
    if (screen == Screen::UgMenu && open_reward()) screen = Screen::UgReward;
    const char* name = screen == Screen::MainMenu         ? kMainMenu
                       : screen == Screen::ModeSelect     ? kModeSelect
                       : screen == Screen::TrackSelect    ? kTrackSelect
                       : screen == Screen::RaceOptions    ? kRaceOptions
                       : screen == Screen::CarSelect      ? kCarSelect
                       : screen == Screen::UgMenu         ? kUgMenu
                       : screen == Screen::UgMap          ? kUgMap
                       : screen == Screen::UgBriefing     ? kUgBriefing
                       : screen == Screen::UgShop         ? kTuning
                       : screen == Screen::UgBrand        ? kPartBrand
                       : screen == Screen::UgRank         ? kUgRank
                       : screen == Screen::UgStats        ? kUgStats
                       : screen == Screen::UgExplained    ? kUgExplained
                       : screen == Screen::UgChooseCar    ? kChooseCar
                       : screen == Screen::UgMagazine     ? kMagazineGiveth
                       : screen == Screen::UgMagazineList ? kUgMagazines
                       : screen == Screen::UgCover        ? kCover
                       : screen == Screen::RideSelect     ? kRideSelect
                       : screen == Screen::Garage         ? garage_.package()
                       : screen == Screen::UgReward       ? reward_.package()
                       : screen == Screen::Profile        ? kProfile
                       : screen == Screen::Credits        ? kCredits
                       : screen == Screen::LoadSave       ? kLoadSave
                                                          : kTuning;
    if (is_options_screen(screen)) name = options_.package(screen);
    if (is_online_screen(screen)) name = OnlineScreens::package(screen);
    const Screen from = screen_;
    background_.reset();
    middle_.reset();
    dialog_.reset();
    bar_.reset();
    question_ = Question::None;
    if ((screen == Screen::UgMap || screen == Screen::TrackSelect) && find_package(packages_, kUgMapBack)) {
        background_ = std::make_unique<PackagePlayer>(require(packages_, kUgMapBack));
        // Platzhalter "Difficulty: Extreme" gehören zur Streckenwahl.
        for (const char* n : {"Difficulty", "Level"}) hide_prefixed(*background_, n);
        hide_track_map(*background_);
    }
    // The bar with the two arrows behind the row of pictures (cars: 0x4bbe99, 0x4c6e4d).
    if (screen == Screen::TrackSelect || screen == Screen::CarSelect || screen == Screen::RideSelect) {
        middle_ = std::make_unique<PackagePlayer>(require(packages_, kBrowserBack));
        hide_named(*middle_, "UpgradeLevelIcon");  // belongs to the parts of the garage (message 0x50fe8c15)
    }
    if (screen == Screen::UgCover) background_ = std::make_unique<PackagePlayer>(require(packages_, kCoverBack));
    player_ = std::make_unique<PackagePlayer>(require(packages_, name));
    screen_ = screen;
    log_line("Frontend: %s", name);
    if (screen == Screen::MainMenu) {
        split_ = false;
        first_car_.reset();
        player_->set_focus(is_options_screen(from)  ? object("Options")
                           : is_online_screen(from) ? object("Online")
                                                    : player_->package().find_object(kQuickRaceButton));
        show_main_description();
    } else if (screen == Screen::Profile) {
        profiles_.setup(*player_);
    } else if (screen == Screen::LoadSave) {
        load_save_.setup(*player_);
    } else if (screen == Screen::UgRank) {
        rank_.set_source(career_.career(), &roster_, &language_);
        rank_.open(*player_, profiles_.current_name());
    } else if (screen == Screen::UgExplained) {
        player_->set_focus(find_named(*player_, "Accept_button"));
    } else if (screen == Screen::UgMagazine) {
        setup_magazine();
    } else if (screen == Screen::UgMagazineList) {
        magazines_.open(career_.career(), *player_);
    } else if (screen == Screen::UgCover) {
        setup_cover();
    } else if (screen == Screen::UgStats) {
        stats_.set_source(career_.career() ? &career_.career()->stats() : nullptr, &language_,
                          options_.settings().options.speed_in_mph);
        stats_.open(*player_);
    } else if (screen == Screen::Credits) {
        // Das Paket setzt auch Leiste und Überschrift selbst.
        credits_.setup(*player_, language_);
    } else if (is_online_screen(screen)) {
        online_.set_data(&tracks_, &language_);
        online_.setup(screen, *player_);
    } else if (is_options_screen(screen))
        options_.setup(screen, *player_, language_);
    else if (screen == Screen::ModeSelect)
        setup_mode_select();
    else if (screen == Screen::TrackSelect)
        setup_track_select();
    else if (screen == Screen::RaceOptions)
        setup_race_options();
    else if (screen == Screen::UgChooseCar || screen == Screen::CarSelect || screen == Screen::RideSelect)
        setup_garage_back(), setup_car_list();
    else if (screen == Screen::Garage) {
        setup_garage_back();
        // Leiste unter jeder Garagenseite außer der Lackwahl, die ihre eigene mitbringt (0x504be0, 0x505780).
        const FengPackage* bar = find_package(packages_, kBrowserBack);
        if (bar && !garage_.own_bar()) middle_ = std::make_unique<PackagePlayer>(*bar);
        garage_.show(*player_, middle_.get(), background_.get(), language_);
    } else if (screen == Screen::UgReward) {
        setup_garage_back();
        if (const FengPackage* bar = find_package(packages_, kBrowserBack))
            middle_ = std::make_unique<PackagePlayer>(*bar);
        garage_.show_frame(middle_.get(), background_.get(), language_);
        if (middle_) {  // the mark beside the picture: "U" (state 4 of 0x4f9b70)
            const int mark = find_named(*middle_, "UpgradeLevelIcon");
            middle_->set_texture(mark, string_hash("UPGRADE_LEVEL_UNIQUE"));
            middle_->set_visible(mark, mark >= 0);
        }
        reward_.setup(*player_, language_);
    } else if (is_career_screen(screen)) {
        if (is_performance_shop(screen)) setup_garage_back();
        if (screen == Screen::UgBrand) {
            if (const FengPackage* bar = find_package(packages_, kBrowserBack))
                middle_ = std::make_unique<PackagePlayer>(*bar);
            garage_.show_frame(middle_.get(), background_.get(), language_);
        }
        career_.setup(screen, *player_, background_.get(), language_);
        if (screen == Screen::UgBrand && middle_) career_.brands().show_arrows(*middle_);
        show_map_track();
        open_career_dialog();
    } else
        setup_garage_back(), show_tuning();
    setup_bar();
    cue_speech(name);
    // Wartet ein Magazin, kommt es vor dem Knotenpunkt (0x4ab640); eine Meldung (Finale) hat Vorrang.
    if (screen == Screen::UgMenu && !dialog_ && career_.career()) {
        career_.career()->award_task_magazines();
        if (career_.career()->new_magazine() >= 0) show(Screen::UgMagazine);
    }
}

// Schnellrennen: Autos und Strecken, die ein Karriere-Event als Belohnung nennt, sind bis zu dessen Sieg gesperrt
// (IsCarUnlocked 0x5a1630, IsTrackUnlocked 0x5a16f0), Autos mit +0xc58 == 0 nie (0x4bc170). Mit geladenem Profil gilt
// das wie im Original von Anfang an; ohne Profil (Testschalter) erst mit begonnener Karriere, sonst ist alles frei.
bool FrontEndFlow::car_open(const MenuCar& car) const {
    const Career* c = career_.career();
    return !c || (!c->active() && !profiles_.has_profile()) || car.unlock_group == 0 ||
           c->car_unlocked(string_hash(car.name));
}

void FrontEndFlow::set_profiles(Profiles* profiles) {
    profiles_.set_data(profiles, career_.career());
    load_save_.set_data(profiles, career_.career());
    if (profiles_.enabled() && !profiles_.has_profile()) show(Screen::Profile);
}

std::u16string FrontEndFlow::text_of(uint32_t label) const {
    const std::u16string* s = language_.find(label);
    return s ? *s : std::u16string();
}

void FrontEndFlow::open_notice(uint32_t message, uint32_t button_label) {
    const FengPackage* p = find_package(packages_, kNotice);
    if (!p) return;
    dialog_ = std::make_unique<PackagePlayer>(*p);
    sounds_.push_back(UiSound::Dialog);
    dialog_->set_label(find_named(*dialog_, "message_blurb"), message);
    const int button = find_named(*dialog_, "button1");
    dialog_->set_label(button, button_label);
    dialog_->set_focus(button);
}

// Antwort der Profilseite: Meldung zeigen oder mit dem neuen Profil ins Hauptmenü.
void FrontEndFlow::profile_result(const ProfileScreens::Outcome& outcome) {
    if (outcome.message) open_notice(outcome.message, kContinueLabel);
    if (!outcome.chosen) return;
    reset_career_state();
    if (const GameOptions* o = profiles_.options()) options_.set_options(*o);
    show(Screen::MainMenu);
}

// Was am Stand des vorigen Profils (or the state before a save game was loaded) hing, beginnt neu.
void FrontEndFlow::reset_career_state() {
    Career* career = career_.career();
    const bool skip_prolog = career_.skip_prolog();  // Entwicklerschalter, nicht je Profil
    std::vector<PartPackage> packages = career_.part_packages();
    career_ = CareerScreens();
    career_.set_career(career);
    career_.set_part_packages(std::move(packages));
    career_.set_skip_prolog(skip_prolog);
    garage_.close();
    request_.reset();
    car_index_ = 0;
    levels_ = {};
    tuning_row_ = 0;
    mode_ = RaceMode::Circuit;
    track_entries_.clear();
    track_index_ = 0;
    series_.clear();
}

void FrontEndFlow::open_trailers() {
    options_.open_trailers();
    show(Screen::OptionsList);
}

void FrontEndFlow::open_load_save(bool saving) {
    load_save_.open(saving, screen_);
    show(Screen::LoadSave);
}

void FrontEndFlow::load_save_result(const LoadSaveScreen::Outcome& outcome) {
    if (outcome.loaded) reset_career_state();
    if (outcome.ask == LoadSaveScreen::Ask::None) return;
    open_question(Question::LoadSave, text_of(LoadSaveScreen::question_text(outcome.ask)));
    if (dialog_) dialog_->set_label(find_named(*dialog_, "button1"), LoadSaveScreen::yes_label(outcome.ask));
}

void FrontEndFlow::press_load_save(MenuKey key) {
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            load_save_.move(key == MenuKey::Up ? -1 : 1, *player_);
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            load_save_.cursor(key == MenuKey::Left ? -1 : 1, *player_);
            break;
        case MenuKey::Accept:
            load_save_result(load_save_.accept(*player_));
            break;
        case MenuKey::Back:
            if (load_save_.typing())
                type_char('\b');
            else
                show(load_save_.from());
            break;
        case MenuKey::Quit:  // press asks before it comes here
        case MenuKey::Delete:
        case MenuKey::Customize:
        case MenuKey::Tutorial:
            break;
    }
}

void FrontEndFlow::open_question(Question question, const std::u16string& text) {
    const FengPackage* p = find_package(packages_, kQuestion);
    if (!p) return;
    dialog_ = std::make_unique<PackagePlayer>(*p);
    question_ = question;
    sounds_.push_back(UiSound::Dialog);
    dialog_->set_text(find_named(*dialog_, "message_blurb"), text);
    dialog_->set_label(find_named(*dialog_, "button1"), kOkLabel);
    dialog_->set_label(find_named(*dialog_, "button2"), kCancelLabel);
    dialog_->set_focus(find_named(*dialog_, "button2"));
}

void FrontEndFlow::press_dialog(MenuKey key) {
    if (question_ == Question::None) {
        if (key != MenuKey::Accept && key != MenuKey::Back) return;
        dialog_.reset();
        if (screen_ == Screen::Garage) garage_result(garage_.answer(key == MenuKey::Accept));
        const bool finale = finale_dialog_;
        finale_dialog_ = false;
        if (finale) show(Screen::UgRank);
        return;
    }
    if (key == MenuKey::Left || key == MenuKey::Right) {
        dialog_->set_focus(find_named(*dialog_, key == MenuKey::Left ? "button1" : "button2"));
        return;
    }
    if (key != MenuKey::Accept && key != MenuKey::Back) return;
    const bool yes = key == MenuKey::Accept && dialog_->focus() == find_named(*dialog_, "button1");
    const Question question = question_;
    question_ = Question::None;
    dialog_.reset();
    if (question == Question::Garage) {
        // Zwei Knöpfe der Garage (ersetzen oder entfernen); die Rücktaste wählt keinen.
        if (key == MenuKey::Back)
            garage_.cancel(), garage_result(GarageScreens::Result::Stay);
        else
            garage_result(garage_.answer(yes));
        return;
    }
    if (question == Question::LoadSave) {
        load_save_result(load_save_.answer(yes, *player_));
        return;
    }
    if (!yes) return;
    switch (question) {
        case Question::DeleteProfile:
            profile_result(profiles_.remove(question_profile_, *player_));
            break;
        case Question::LogOut:
            save_ = true;  // das laufende Profil bleibt geladen, bis ein anderes gewählt ist
            show(Screen::Profile);
            break;
        case Question::Quit:
            quit_ = true;
            break;
        case Question::PerformancePart:
            career_.take_part(language_, garage_.part_database().get());
            show(Screen::UgShop);
            break;
        case Question::Reward:
            take_reward();
            break;
        case Question::Series:
            start_quick_race();
            break;
        case Question::LoadSave:
        case Question::Garage:
        case Question::None:
            break;
    }
}

void FrontEndFlow::press_profile(MenuKey key) {
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            profiles_.move(key == MenuKey::Up ? -1 : 1, *player_);
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            profiles_.cursor(key == MenuKey::Left ? -1 : 1, *player_);
            break;
        case MenuKey::Accept:
            profile_result(profiles_.accept(*player_));
            break;
        case MenuKey::Back:
            // Die Seite hat kein Zurück (0x4183b0); beim Tippen ist es die Rücktaste.
            if (profiles_.typing()) type_char('\b');
            break;
        case MenuKey::Delete: {
            question_profile_ = profiles_.selected();
            if (question_profile_.empty()) break;
            std::u16string text = text_of(kDeleteQuestion);
            const size_t at = text.find(u"%s");
            if (at != std::u16string::npos) text.replace(at, 2, widen(question_profile_));
            open_question(Question::DeleteProfile, text);
            break;
        }
        case MenuKey::Quit:
        case MenuKey::Customize:
        case MenuKey::Tutorial:
            break;
    }
}

void FrontEndFlow::type_char(char c) {
    if (!typing()) return;
    if (screen_ == Screen::LoadSave)
        load_save_result(load_save_.type(c, *player_));
    else if (is_online_screen(screen_))
        online_result(online_.type(c, *player_));
    else
        profile_result(profiles_.type(c, *player_));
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
    options_.set_saves(profiles_.has_profile());
    const std::optional<Screen> next = options_.press(screen_, key, *player_, language_);
    if (next == Screen::LoadSave)
        open_load_save(options_.save_chosen());
    else if (next)
        show(*next);
    else if (const std::optional<uint32_t> message = options_.take_dialog())
        open_dialog(*message);
}

void FrontEndFlow::open_career_dialog() {
    const std::optional<uint32_t> message = career_.take_dialog();
    if (!message) return;
    open_dialog(*message);
    finale_dialog_ = CareerScreens::is_finale_message(*message);
    const std::u16string* text = language_.find(*message);
    const size_t at = text ? text->find(u"%d") : std::u16string::npos;
    if (!dialog_ || at == std::u16string::npos) return;
    std::u16string filled = *text;
    filled.replace(at, 2, widen(std::to_string(career_.dialog_count())));
    set_named_text(*dialog_, "message_blurb", filled);
}

// "Hot Off The Press" (Füllung 0x4c90c0): Name und Kurztext des ersten wartenden Magazins. MagazineCover ist hier ein
// Text ("Hot off the press!", Label 0x731eeb7b, gesetzt über 0x495f00); die Titelbilder (MagCover01/02, MagThumb01..08)
// gehören zum MAGAZINES-Bildschirm und sind noch nicht gebaut.
void FrontEndFlow::setup_magazine() {
    const int slot = career_.career() ? career_.career()->new_magazine() : -1;
    if (slot < 0) return;  // ohne wartendes Magazin bleibt der Pakettext, OK führt in den Knotenpunkt
    player_->set_label(find_named(*player_, "MagazineName"), magazine_name_key(slot));
    player_->set_label(find_named(*player_, "MagazineBlurb"), magazine_blurb_key(slot));
    player_->set_label(find_named(*player_, "MagazineCover"), kHotOffThePressLabel);
}

// Tasten der Magazinliste (0x4e9730). "View Magazine": Ton 4 und Titelseite, wenn gewonnen, sonst Ton 7.
void FrontEndFlow::press_magazines(MenuKey key) {
    if (key == MenuKey::Accept) {
        const bool owned = magazines_.selected_owned();
        sounds_.push_back(owned ? UiSound::Select : UiSound::Refused);
        if (owned) open_cover(magazines_.selected());
        return;
    }
    const int dx = key == MenuKey::Left ? -1 : key == MenuKey::Right ? 1 : 0;
    const int dy = key == MenuKey::Up ? -1 : key == MenuKey::Down ? 1 : 0;
    if (dx == 0 && dy == 0) return;
    const MagazineScreen::Move moved = magazines_.move(dx, dy, *player_);
    if (moved != MagazineScreen::Move::None)
        sounds_.push_back(moved == MagazineScreen::Move::Moved ? static_cast<UiSound>(key) : UiSound::Refused);
}

void FrontEndFlow::open_cover(int slot) {
    Career* c = career_.career();
    const MagazineCover* cover = c ? c->magazine_cover(slot) : nullptr;
    if (!cover || !covers_) return;
    cover_ = *cover;
    save_ = true;  // bei einem alten Stand ist die Wahl eben erst gefallen
    show(Screen::UgCover);
}

bool FrontEndFlow::in_career() const {
    if (!career_.career() || !career_.career()->active()) return false;
    if (screen_ == Screen::Garage) return garage_career_;
    if (screen_ == Screen::UgStats) return stats_from_ != Screen::MainMenu;
    return is_career_screen(screen_) || screen_ == Screen::UgRank || screen_ == Screen::UgChooseCar ||
           screen_ == Screen::UgMagazine || screen_ == Screen::UgMagazineList || screen_ == Screen::UgReward;
}

// Where Speed.exe asks for speech (docs/module-audio.md "Speech"): the ctor of a career screen (0x4cd2a0, once per
// career), the event briefing (0x4c53c0) and the magazine cover (0x513780).
void FrontEndFlow::cue_speech(const std::string& package) {
    std::string what = package;
    if (screen_ == Screen::UgShop) what += ":" + std::to_string(career_.shop().path());  // one line per part
    if (screen_ == Screen::UgBriefing) what += ":" + std::to_string(career_.briefing_event());
    if (what == spoken_screen_) return;
    spoken_screen_ = what;
    speech_.push_back("leave");
    if (screen_ == Screen::UgCover) {
        const int name = cover_.choice.name;
        char cue[16];
        if (name >= 0 && size_t(name) < covers_->names.size()) {
            std::snprintf(cue, sizeof(cue), "cover %08x", covers_->names[size_t(name)]);
            speech_.push_back(cue);
        }
    }
    if (!in_career()) return;
    speech_.push_back("screen " + (screen_ == Screen::UgShop ? what : package));
    if (screen_ == Screen::UgChooseCar) speech_.push_back("screen " + package + ":2");  // 0x4c40d2
    if (screen_ == Screen::UgReward)                                                    // 0x4c6c00, 0x4c76d0
        speech_.push_back((reward_.giver() == RewardGiver::Junkman ? "junkman " : "samantha ") +
                          std::to_string(career_.career()->pending_reward()));
    if (screen_ != Screen::UgBriefing) return;
    const CareerEvent* e = career_.career()->event(career_.briefing_event());
    if (!e) return;
    speech_.push_back("briefing " + std::to_string(e->id));
    // Events with a reward of kind 1 get a second line about the rival (0x4c5474, 0x4c6319).
    if (std::any_of(e->rewards.begin(), e->rewards.end(), [](const CareerReward& r) { return r.kind == 1; }))
        speech_.push_back("rival " + std::to_string(e->id));
}

const CoverPose* FrontEndFlow::cover_pose() const {
    const int i = cover_.choice.pose;
    if (screen_ != Screen::UgCover || i < 0 || size_t(i) >= covers_->poses.size()) return nullptr;
    return &covers_->poses[size_t(i)];
}

// Bilder der Titelseite (0x51bc80): MagazineBack ist der Hintergrund, MagazineFront der Zeitschriftenkopf,
// MagazineChick das Model. Die Schlagzeile (0x513f92) bleibt leer: in allen 30 Sätzen der Tabelle 2 sind der Text
// und die Flags +0x8c, +0x90 null.
void FrontEndFlow::setup_cover() {
    const MagazineCoverData& d = *covers_;
    const CoverChoice& k = cover_.choice;
    auto texture = [](PackagePlayer& p, const char* name, uint32_t hash) {
        const int o = find_named(p, name);
        if (o < 0) return;
        p.set_texture(o, hash);
        p.set_visible(o, hash != 0);
    };
    // Die Indizes kommen aus dem Spielstand: außerhalb der Tabellen bleibt das Feld leer.
    auto at = [](const auto& table, int i) { return i >= 0 && size_t(i) < table.size() ? &table[size_t(i)] : nullptr; };
    const CoverBackground* back = at(d.backgrounds, k.background);
    const CoverMasthead* head = at(d.mastheads, k.masthead);
    const CoverModel* model = at(d.models, k.model);
    texture(*background_, "MagazineBack", back ? back->texture : 0);
    texture(*player_, "MagazineFront", head ? head->texture : 0);
    texture(*player_, "MagazineChick", model ? model->texture : 0);
    hide_prefixed(*player_, "MagazineText");
}

void FrontEndFlow::close_magazine() {
    if (!career_.career()) return show(Screen::MainMenu);
    career_.career()->magazine_shown(career_.career()->new_magazine());
    save_ = true;
    show(Screen::UgMenu);  // zeigt das nächste wartende
}

// The reward screen of the event that was just won. The movie of that event follows it (0x4c72d0).
bool FrontEndFlow::open_reward() {
    Career* c = career_.career();
    const CareerEvent* e = c && c->pending_reward() ? c->event(c->pending_reward()) : nullptr;
    if (!e) return false;
    if (reward_.open(*c, *e, garage_.make_shop(*c, c->car()))) {
        garage_.open(*c, c->car());  // for the name plate and the bars around the row
        return true;
    }
    c->set_pending_reward(0);
    return false;
}

void FrontEndFlow::press_reward(MenuKey key) {
    if (key == MenuKey::Left || key == MenuKey::Right) {
        // The row has ends: a key that does not move it stays silent.
        if (reward_.move(key == MenuKey::Left ? -1 : 1, *player_, language_))
            sounds_.push_back(static_cast<UiSound>(key));
    } else if (key == MenuKey::Accept) {
        sounds_.push_back(UiSound::Select);
        if (reward_.intro()) return reward_.end_intro(*player_);
        open_question(Question::Reward, text_of(kRewardQuestion));
        if (dialog_) dialog_->set_focus(find_named(*dialog_, "button1"));
    }
}

void FrontEndFlow::take_reward() {
    Career* c = career_.career();
    reward_.take();
    const CareerEvent* e = c->event(c->pending_reward());
    if (e && !e->movie_won.empty()) movie_ = MenuMovie{e->movie_won};
    c->set_pending_reward(0);
    reward_.close();
    garage_.close();
    save_ = true;
    show(Screen::UgMenu);
}

void FrontEndFlow::set_career(Career* career) {
    career_.set_career(career);
    if (!career) return;
    career->set_cover_data(covers_);
    career->set_part_database(garage_.part_database());  // for the stars of the tournaments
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

// The explainer of the focused mode (0x4b7d32: only drag and drift have one, 0x4c3a40 picks the movie).
void FrontEndFlow::play_tutorial() {
    if (screen_ != Screen::ModeSelect || dialog_) return;
    for (const auto& [o, m] : mode_buttons_) {
        if (o != player_->focus() || (m != RaceMode::Drag && m != RaceMode::Drift)) continue;
        movie_ = MenuMovie{m == RaceMode::Drag ? "eng_drag" : "drift"};
        movie_->tutorial = true;
        sounds_.push_back(UiSound::Select);
    }
}

void FrontEndFlow::open_mode_list(const std::string& explainer) {
    mode_ = explainer == "drift" ? RaceMode::Drift : RaceMode::Drag;
    show(Screen::ModeSelect);
}

void FrontEndFlow::movie_before_the_briefing() {
    const uint32_t id = career_.briefing_event();
    const CareerEvent* e = career_.career()->event(id);
    if (e && movie_before_briefing(id) && !e->movie_before.empty()) movie_ = MenuMovie{e->movie_before, false, id};
}

void FrontEndFlow::open_briefing(uint32_t event) {
    if (!career_.career() || !career_.career()->active()) return;
    career_.pick_event(event);
    show(Screen::UgBriefing);
}

void FrontEndFlow::open_underground_menu() {
    garage_.close();
    if (career_.career() && career_.career()->active()) show(career_.hub());
}

void FrontEndFlow::open_career_garage() {
    if (career_.career() && career_.career()->active()) open_garage(career_.career()->car(), true);
}

// GarageMain.fng as background: name of the player, style points and reputation, in a career the bank as well.
void FrontEndFlow::setup_garage_back() {
    const FengPackage* garage = find_package(packages_, kGarageMain);
    if (!garage) return;
    background_ = std::make_unique<PackagePlayer>(*garage);
    for (const char* n : {"cashola", "LoadingVinyl"})
        background_->set_visible(background_->package().find_object(feng_hash(n)), false);
    show_garage_name();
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
    if (!split_) hide_prefixed(*player_, "splitscreenheader");
    mode_buttons_.clear();
    split_button_ = -1;
    for (int n = 1; n <= kModeSlots; ++n) {
        const int o = object(("Mode_" + std::to_string(n)).c_str());
        player_->set_visible(o, false);
        player_->set_enabled(o, false);
    }
    int slot = 1;
    int focus = -1;
    const auto offer = [&](int button, uint32_t label) {
        player_->set_visible(button, true);
        player_->set_enabled(button, true);
        player_->set_label(button, label);
    };
    for (const ModeEntry& e : kModes) {
        // FUN_004b6fe0 graut einen Modus ohne Strecken aus (FUN_004ab5c0 zählt Strecken mit Maskenbit).
        bool has_track = false;
        for (const TrackInfo& t : tracks_) has_track = has_track || t.allows(e.mode);
        if (!has_track || !quick_race().of(e.mode).unlocked) continue;
        if (e.mode == RaceMode::SeveralTracks && !options_.settings().multi_track) continue;
        // Split screen has no lap knockout and no free run (0x4b783f, 0x4b793f), and no series of tracks.
        if (split_ &&
            (e.mode == RaceMode::LapKnockout || e.mode == RaceMode::FreeRun || e.mode == RaceMode::SeveralTracks))
            continue;
        const int o = object(("Mode_" + std::to_string(slot++)).c_str());
        if (o < 0) break;
        offer(o, e.label);
        mode_buttons_.push_back({o, e.mode});
        if (focus < 0 || e.mode == mode_) focus = o;  // zuletzt gewählter Modus, sonst der erste
    }
    // The button of the split screen page takes the free slot after the modes.
    if (!split_) {
        split_button_ = object(("Mode_" + std::to_string(slot)).c_str());
        if (split_button_ >= 0) offer(split_button_, kSplitScreenLabel);
    }
    player_->set_focus(focus);
    on_focus_changed();
}

void FrontEndFlow::on_focus_changed() {
    show_main_description();
    if (screen_ != Screen::ModeSelect) return;
    if (split_button_ >= 0 && split_button_ == player_->focus())
        player_->set_label(object("Description"), kSplitScreenLabel);
    for (const auto& [o, m] : mode_buttons_) {
        if (o != player_->focus()) continue;
        for (const ModeEntry& e : kModes)
            if (e.mode == m)
                player_->set_label(object("Description"),
                                   split_ && m == RaceMode::Circuit ? kSplitCircuitText : e.description);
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
                // The original logs in first (MU_Online_NetworkLogin.fng). There are no accounts any more.
                show(Screen::OnlineMenu);
            else if (object_hash == feng_hash("Customize") && career_.career() && !cars_.empty())
                show(Screen::RideSelect);
            else if (object_hash == feng_hash("STATISTICS")) {
                stats_from_ = Screen::MainMenu;
                show(Screen::UgStats);
            } else
                // CUSTOMIZE RIDE braucht die Karrieredaten.
                open_dialog(kFeatureDisabledText);
            break;
        case Screen::ModeSelect:
            if (split_button_ >= 0 && player_->package().objects[split_button_].hash == object_hash) {
                split_ = true;
                show(Screen::ModeSelect);
                return;
            }
            for (const auto& [o, m] : mode_buttons_) {
                if (player_->package().objects[o].hash != object_hash) continue;
                mode_ = m;
                online_car_ = false;
                series_.clear();
                show(cars_.empty() ? after_car() : Screen::CarSelect);
                return;
            }
            break;
        case Screen::TrackSelect:
            accept_track();
            break;
        case Screen::RaceOptions:  // on every row (0xc407210)
            if (mode_ == RaceMode::SeveralTracks)
                show(Screen::TrackSelect);
            else
                start_quick_race();
            break;
        case Screen::UgMenu:
        case Screen::UgMap:
        case Screen::UgBriefing:
        case Screen::UgShop:
        case Screen::UgBrand:
            if (screen_ == Screen::UgMenu && object_hash == feng_hash("UGRanking")) {
                show(Screen::UgRank);
            } else if (screen_ == Screen::UgMenu && object_hash == feng_hash("Magazines")) {
                show(Screen::UgMagazineList);
            } else if (screen_ == Screen::UgMenu && object_hash == feng_hash("STATISTICS")) {
                stats_from_ = Screen::UgMenu;
                show(Screen::UgStats);
            } else if (screen_ == Screen::UgMenu && object_hash == feng_hash("CUSTOMIZE")) {
                // Garage der Karriere (0x504990(1, "MU_Garage.fng"), Caliko06 garage.md Abschnitt 1).
                // The first visit of a career begins with a movie (0x4eb05e).
                if (career_.career() && !career_.career()->garage_movie_seen()) {
                    career_.career()->mark_garage_movie_seen();
                    save_ = true;
                    movie_ = MenuMovie{kGarageMovie, true};
                }
                open_career_garage();
            } else if (screen_ == Screen::UgMenu && object_hash == feng_hash("SAVE") && profiles_.has_profile()) {
                open_load_save(true);  // 0x4eb0d1; without a profile career_ only saves the running state
            } else if (const auto next = career_.accept(screen_, object_hash)) {
                show(*next);
                if (screen_ == Screen::UgBriefing) movie_before_the_briefing();
            } else if (const auto question = career_.take_question()) {
                open_question(Question::PerformancePart, text_of(*question));
                if (dialog_) dialog_->set_focus(find_named(*dialog_, "button1"));  // recording of the original
            } else if (screen_ == Screen::UgShop) {
                career_.move(screen_, 0, 0, *player_, background_.get(), language_);
                if (const auto refusal = career_.take_dialog()) open_notice(*refusal, kOkLabel);
            } else
                open_career_dialog();
            break;
        case Screen::RideSelect:
            open_garage(car(), false);
            break;
        case Screen::Garage:
            garage_result(garage_.accept());
            break;
        case Screen::CarSelect:
        case Screen::Tuning:
            if (split_ && !first_car_) {  // now player 2 chooses, from a stock car
                first_car_ = SecondCar{car(), ride_upgrades(), ride_parts(), ride_turbo_brand()};
                first_levels_ = std::exchange(levels_, {});
                show(Screen::CarSelect);
                break;
            }
            show(after_car());
            break;
        case Screen::Options:
        case Screen::OptionsList:
        case Screen::OptionsControls:
        case Screen::OptionsTrax:
        case Screen::OptionsHud:
        case Screen::Profile:
        case Screen::Credits:
        case Screen::UgExplained:
            // Willkommenstext 0x4b37d0: Accept legt die Karriere an, Exit geht zurück.
            if (object_hash == feng_hash("Accept_button"))
                career_.begin_prolog();  // Film 01_DAY und Event 0 startet die App über take_career_start()
            else
                show(Screen::MainMenu);
            break;
        case Screen::UgChooseCar:
            if (!cars_.empty()) show(career_.buy_first_car(cars_[car_index_].name, cars_[car_index_].price));
            break;
        case Screen::UgRank:
        case Screen::UgMagazine:
            close_magazine();
            break;
        case Screen::UgMagazineList:  // eigene Tasten (press_magazines)
        case Screen::UgReward:        // press_reward
        case Screen::OnlineMenu:      // press_online
        case Screen::OnlineModes:
        case Screen::OnlineGames:
        case Screen::OnlineRoom:
        case Screen::LoadSave:  // press_load_save
        case Screen::UgStats:
        case Screen::UgCover:  // Titelseite: nur Zurück (Zeile mit UgCover in press)
            break;             // eigene Tasten (press_options, press_profile)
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
    ++presses_;
    // Der Ton gehört zur Taste (FEScreenSound 0x4cd180); wo die Taste nichts tut, bleibt es still.
    const bool arrow = key == MenuKey::Up || key == MenuKey::Down || key == MenuKey::Left || key == MenuKey::Right;
    static_assert(int(MenuKey::Up) == int(UiSound::Up) && int(MenuKey::Down) == int(UiSound::Down) &&
                      int(MenuKey::Left) == int(UiSound::Left) && int(MenuKey::Right) == int(UiSound::Right),
                  "MenuKey und UiSound zählen die Pfeile gleich");
    // Die Titelseite kennt nur Zurück (0x513c90).
    if (screen_ == Screen::UgCover && !dialog_ && key != MenuKey::Back) return;
    if (screen_ == Screen::UgReward && !dialog_) return press_reward(key);
    // Auf der Profilseite gibt es kein Zurück und beim Tippen keine Pfeiltöne.
    const bool on_profile = screen_ == Screen::Profile && !dialog_;
    const bool silent = on_profile && (key == MenuKey::Back || (arrow && profiles_.typing()));
    const bool typed = screen_ == Screen::LoadSave && typing() && (key == MenuKey::Back || arrow);
    // Die Magazinliste wählt ihre Töne selbst (press_magazines).
    if (silent || typed || (screen_ == Screen::UgMagazineList && !dialog_ && key != MenuKey::Back)) {
    } else if (arrow && (!dialog_ || question_ != Question::None))
        sounds_.push_back(static_cast<UiSound>(key));
    else if (key == MenuKey::Accept || (key == MenuKey::Customize && screen_ == Screen::CarSelect && !dialog_ &&
                                        car_kind() == MenuCarKind::Customizable))
        sounds_.push_back(UiSound::Select);
    else if (key == MenuKey::Back)
        sounds_.push_back(UiSound::Back);
    if (dialog_) {
        press_dialog(key);
        return;
    }
    if (key == MenuKey::Quit) {  // the key Q the bar shows
        if (bar_ && bar_->has(BarAction::Quit) && !typing() && !capturing()) ask_quit();
        return;
    }
    if (screen_ == Screen::UgMagazineList && key != MenuKey::Back) {
        press_magazines(key);
        return;
    }
    if (screen_ == Screen::Profile) {
        press_profile(key);
        return;
    }
    if (screen_ == Screen::LoadSave) {
        press_load_save(key);
        return;
    }
    if (is_online_screen(screen_)) {
        press_online(key);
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
            } else if (screen_ == Screen::UgChooseCar || screen_ == Screen::CarSelect ||
                       screen_ == Screen::RideSelect) {
                step_car(dx);
            } else if (screen_ == Screen::Tuning) {
                if (dy != 0)
                    tuning_row_ = (tuning_row_ + 9 + dy) % 9, show_tuning();
                else
                    change_level(dx);
            } else if (screen_ == Screen::UgRank) {
                if (dx != 0) rank_.move(dx, *player_);
            } else if (screen_ == Screen::UgStats) {
                if (dx != 0) stats_.move(dx, *player_);
            } else if (screen_ == Screen::UgMap || is_performance_shop(screen_)) {
                career_.move(screen_, dx, dy, *player_, background_.get(), language_);
                if (screen_ == Screen::UgBrand && middle_) career_.brands().show_arrows(*middle_);
                show_map_track();
                if (screen_ == Screen::UgShop) cue_speech(kTuning);
            } else if (screen_ == Screen::TrackSelect) {
                move_track((dx + dy) < 0 ? -1 : 1);
            } else if (screen_ == Screen::RaceOptions) {
                if (dx != 0)
                    step_race_option(dx);
                else
                    player_->move_focus(0, dy);
            } else if (screen_ == Screen::ModeSelect && dx != 0 && options_.settings().multi_track) {
                // The series of tracks takes the seventh button, so Left and Right switch the split screen page.
                split_ = !split_;
                show(Screen::ModeSelect);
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
                    is_performance_shop(screen_) || screen_ == Screen::RideSelect || screen_ == Screen::Garage ||
                    screen_ == Screen::UgChooseCar || screen_ == Screen::UgMagazine)
                    on_accept(0);
                else if (focus >= 0)
                    on_accept(player_->package().objects[focus].hash);
                else if (screen_ == Screen::TrackSelect)
                    on_accept(0);
            }
            break;
        }
        case MenuKey::Back:
            // Zurück 0x911ab364: Modusauswahl -> Hauptmenü (0x4b7a94), Autowahl -> Modusauswahl, im Hauptmenü
            // nach Rückfrage abmelden (0x4b35d1, dann MU_UG_NewOrLoad_PC2.fng bei 0x4b3399). Without a
            // profile (test switches, no career data) there is nothing to log out of: ask about quitting.
            if (screen_ == Screen::MainMenu && profiles_.has_profile())
                open_question(Question::LogOut, text_of(kLogOutQuestion));
            else if (screen_ == Screen::MainMenu)
                ask_quit();
            else if (screen_ == Screen::ModeSelect && split_)
                split_ = false, show(Screen::ModeSelect);
            else if (screen_ == Screen::ModeSelect)
                show(Screen::MainMenu);
            else if (screen_ == Screen::TrackSelect)
                leave_track_select();
            else if (screen_ == Screen::RaceOptions) {
                save_ = true;
                show(mode_ != RaceMode::SeveralTracks ? Screen::TrackSelect
                     : cars_.empty()                  ? Screen::ModeSelect
                                                      : Screen::CarSelect);
            } else if (screen_ == Screen::Credits)
                show(Screen::Options);
            else if (screen_ == Screen::UgRank)
                show(Screen::UgMenu);
            else if (screen_ == Screen::UgStats)
                show(stats_from_);
            else if (screen_ == Screen::UgMagazineList)
                show(Screen::UgMenu);
            else if (screen_ == Screen::UgCover)
                show(Screen::UgMagazineList);
            else if (screen_ == Screen::UgMagazine)
                close_magazine();
            else if (screen_ == Screen::UgExplained)
                show(Screen::MainMenu);
            else if (screen_ == Screen::UgChooseCar)
                break;                                              // das erste Auto muss gewählt werden
            else if (screen_ == Screen::CarSelect && first_car_) {  // back to player 1
                levels_ = first_levels_;
                first_car_.reset();
                show(Screen::CarSelect);
            } else if (screen_ == Screen::CarSelect)
                show(online_car_ ? Screen::OnlineMenu : Screen::ModeSelect);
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
            if (screen_ == Screen::CarSelect && car_kind() == MenuCarKind::Customizable) show(Screen::Tuning);
            if (screen_ == Screen::Garage) {
                garage_result(garage_.extra());
            }
            break;
        case MenuKey::Tutorial:
            play_tutorial();
            break;
        case MenuKey::Delete:
        case MenuKey::Quit:
            break;  // Delete: only on the profile page, Quit: above
    }
}

void FrontEndFlow::setup_bar() {
    bar_ = MenuBar::for_screen(find_package(packages_, kMenubar), *player_);
    // Only the player's own cars can be customized (0x4bcb00, 0x4bd147).
    const bool fixed_car = screen_ == Screen::CarSelect && car_kind() != MenuCarKind::Customizable;
    if (bar_ && (fixed_car || (screen_ == Screen::Garage && !garage_.has_extra()))) bar_->hide(BarAction::Extra);
}

void FrontEndFlow::ask_quit() {
    open_question(Question::Quit, text_of(kQuitQuestion));
}

// Clicks on the bar (0x4e7320). While a window is open only its answers count (0x4e7600): NEXT is its button, BACK
// closes it.
void FrontEndFlow::press_bar(BarAction action) {
    if (typing()) {
        // NEXT takes the name that is being typed, everything else drops it.
        type_char(action == BarAction::Next ? '\r' : '\x1b');
        if (action != BarAction::Quit) return;
    }
    switch (action) {
        case BarAction::Back:
            press(MenuKey::Back);
            break;
        case BarAction::Next:
            if (!capturing()) press(MenuKey::Accept);
            break;
        case BarAction::Quit:
            if (!dialog_ && !capturing()) ask_quit();
            break;
        case BarAction::Extra:
            if (!dialog_) press(MenuKey::Customize);
            break;
        case BarAction::DeleteProfile:
            if (!dialog_) press(MenuKey::Delete);
            break;
    }
}

void FrontEndFlow::point_dialog(const MenuMouse& mouse) {
    const int button = mouse.button(*dialog_);
    if (button < 0) return;
    dialog_->set_focus(button);
    if (mouse.clicked()) press(MenuKey::Accept);
}

// Screens that are a list of buttons: the first one under the pointer gets the focus (0x4eff20).
std::optional<MenuKey> FrontEndFlow::point_buttons(const MenuMouse& mouse) {
    const int button = mouse.button(*player_);
    if (button < 0) return std::nullopt;
    if (button != player_->focus()) {
        player_->set_focus(button);
        on_focus_changed();
    }
    return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
}

// Nine paths with a field per level (our own page, career_shop.h): a click looks at that level, one on the level that
// is already chosen takes it. The original covers the whole page with "mouse_over_select".
void FrontEndFlow::point_parts(const MenuMouse& mouse) {
    if (!mouse.clicked()) return;
    const bool shop = screen_ == Screen::UgShop;
    for (int row = 0; row < 9; ++row) {
        for (int level = 0; level <= 3; ++level) {
            if (!mouse.in_rect(*player_, "Upgrade_" + std::to_string(level) + "_" + std::to_string(row + 1))) continue;
            int& tuned = levels_[size_t(kTuningPath[row])];
            const bool chosen = shop ? career_.shop().row() == row && career_.shop().level() == level
                                     : tuning_row_ == row && tuned == level;
            if (shop && chosen) {
                press(MenuKey::Accept);
            } else if (shop) {
                career_.look_at_part(row, level);
                career_.move(screen_, 0, 0, *player_, background_.get(), language_);
                cue_speech(kTuning);
            } else {
                tuning_row_ = row;
                tuned = level;
                show_tuning();
            }
            if (!chosen) sounds_.push_back(UiSound::Right);
            return;
        }
    }
}

static std::optional<MenuKey> point_reward(const MenuMouse& mouse, const PackagePlayer& page,
                                           const RewardScreens& reward) {
    if (!mouse.clicked()) return std::nullopt;
    const std::optional<MenuKey> arrow = mouse.arrow(page);
    if (arrow && !reward.intro()) return arrow;
    const bool taken = mouse.over(page, "mouse_over_select") || mouse.over(page, "button");
    return taken ? std::optional(MenuKey::Accept) : std::nullopt;
}

std::optional<MenuKey> FrontEndFlow::point_screen(const MenuMouse& mouse) {
    switch (screen_) {
        case Screen::Options:
        case Screen::OptionsList:
        case Screen::OptionsControls:
        case Screen::OptionsTrax:
        case Screen::OptionsHud:
            return options_.point(screen_, mouse, *player_, language_);
        case Screen::Profile:
            return profiles_.point(mouse, *player_);
        case Screen::LoadSave:
            return load_save_.point(mouse, *player_);
        case Screen::OnlineMenu:
        case Screen::OnlineModes:
        case Screen::OnlineGames:
        case Screen::OnlineRoom:
            return online_.point(screen_, mouse, *player_);
        case Screen::UgMagazineList:
            return magazines_.point(mouse, *player_);
        case Screen::Garage: {
            const GarageScreens::Click click = garage_.point(mouse, *player_);
            if (click.changed) garage_result(GarageScreens::Result::Stay);
            return click.key;
        }
        case Screen::Tuning:
        case Screen::UgShop:
            point_parts(mouse);
            return std::nullopt;
        case Screen::RaceOptions:
            return point_race_options(mouse);
        case Screen::TrackSelect:
        case Screen::CarSelect:
        case Screen::RideSelect:
        case Screen::UgChooseCar:
        case Screen::UgMap:
        case Screen::UgBrand:
        case Screen::UgRank:
        case Screen::UgStats:
            if (!mouse.clicked()) return std::nullopt;
            if (const std::optional<MenuKey> arrow = mouse.arrow(*player_)) return arrow;
            return mouse.over(*player_, "mouse_over_select") ? std::optional(MenuKey::Accept) : std::nullopt;
        case Screen::UgReward:
            return point_reward(mouse, *player_, reward_);
        case Screen::ModeSelect:
            // The hint "[T] Play ... Tutorial" beside drag and drift takes a click too (0x4b7dd0).
            if (mouse.clicked() &&
                (mouse.in_rect(*player_, "mouse_over_select_01") || mouse.in_rect(*player_, "mouse_over_select_02")))
                return MenuKey::Tutorial;
            return point_buttons(mouse);
        case Screen::MainMenu:
        case Screen::UgMenu:
        case Screen::UgBriefing:
        case Screen::UgExplained:
        case Screen::UgMagazine:
            return point_buttons(mouse);
        case Screen::UgCover:
        case Screen::Credits:
            break;  // only the bar
    }
    return std::nullopt;
}

void FrontEndFlow::point(const MenuPointer& pointer, const std::vector<Font>* fonts) {
    if (!pointer.moved && !pointer.clicked) return;
    const MenuMouse mouse(pointer, fonts, &language_);
    if (bar_) {
        if (const std::optional<BarAction> action = bar_->point(mouse)) {
            if (pointer.clicked) press_bar(*action);
            return;
        }
    }
    if (dialog_) {
        point_dialog(mouse);
        return;
    }
    if (typing() && pointer.clicked && !mouse.over(*player_, "NewProfile")) type_char('\x1b');
    if (const std::optional<MenuKey> key = point_screen(mouse)) press(*key);
}

void FrontEndFlow::update(float dt_ms) {
    if (background_) background_->update(dt_ms);
    if (middle_) middle_->update(dt_ms);
    if (bar_) bar_->update(dt_ms);
    if (dialog_) dialog_->update(dt_ms);
    chyron_.update(dt_ms / 1000.0f);
    player_->update(dt_ms);
    if (screen_ == Screen::Profile) profiles_.update(dt_ms, *player_);
    if (screen_ == Screen::LoadSave) load_save_.update(dt_ms, *player_);
    if (is_online_screen(screen_)) online_.update(screen_, dt_ms, *player_);
    if (screen_ == Screen::Credits) credits_.update(dt_ms, *player_);
    handle_notifications();
    show_performance();
    show_style();
}

std::optional<RaceRequest> FrontEndFlow::take_race_request() {
    std::optional<RaceRequest> r;
    r.swap(request_);
    return r;
}

}  // namespace nfsu::frontend
