// USER PROFILE auf den Originalpaketen ohne Grafik: anlegen, laden, wechseln, löschen, Spielstand je Profil.
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/menu_input.h"
#include "game/career.h"
#include "game/profiles.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;
using nfsu::test::TempFolder;

namespace {

constexpr uint32_t kExists = 0xe4be358d, kTooMany = 0x797e05e6, kNewLabel = 0x97a7ed57;

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

bool shown(const PackagePlayer& p, const std::string& name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).visible;
}
std::string text(const PackagePlayer& p, const std::string& name) {
    const int o = find_named(p, name);
    if (o < 0 || !p.state(size_t(o)).has_text) return {};
    std::string out;
    for (const char16_t c : p.state(size_t(o)).text) out += char(c);
    return out;
}
uint32_t label(const PackagePlayer& p, const std::string& name) {
    const int o = find_named(p, name);
    return o >= 0 && !p.state(size_t(o)).has_text ? p.state(size_t(o)).label_hash : 0;
}
std::string focused(const PackagePlayer& p) {
    return p.focus() >= 0 ? p.package().objects[size_t(p.focus())].name : std::string("(keiner)");
}
std::string dialog_package(const FrontEndFlow& flow) {
    return flow.dialog() ? flow.dialog()->package().name : std::string("(keins)");
}
void type(FrontEndFlow& flow, const std::string& s) {
    for (const char c : s) flow.type_char(c);
}
// One press of Escape the way the menu reads it from the keyboard.
struct EscapeKey {
    struct Keyboard {
        bool down = false;
        bool key_down(int k) const { return down && k == VK_ESCAPE; }
        static HWND handle() { return nullptr; }
        static std::string take_chars() { return {}; }
    };
    FrontEndFlow& flow;
    Keyboard keys{};
    MenuInput input{};
    void operator()() {
        keys.down = true;
        poll_front_end(input, keys, flow);
        keys.down = false;
        poll_front_end(input, keys, flow);
    }
};
// Hauptmenü -> Rückfrage -> OK.
void log_out(FrontEndFlow& flow) {
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
}

}  // namespace

NFSU_TEST_DATA(frontend_profile_showroom_fe_skyline) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    const CarPreset* preset = find_car_preset(presets, string_hash("FE_SKYLINE"));
    check(preset && preset->car == "SKYLINE" && !preset->parts.empty(),
          "FE_SKYLINE ist ein Preset-Auto des Skyline mit Anbauteilen");
    if (!preset) return;
    const TempFolder folder("nfsu_test_fe_showroom");
    Career career = load_career(game_dir);
    Profiles profiles(folder.path());
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);
    flow.update(3000);
    check(flow.screen() == FrontEndFlow::Screen::Profile, "ohne Profil zuerst die Profilwahl");
    const std::optional<CarPreset>& showroom = flow.showroom_preset();
    check(showroom && showroom->car == preset->car && showroom->parts == preset->parts,
          "Profilseite nutzt den FE_SKYLINE-Preset-Ride");
}

NFSU_TEST_DATA(frontend_profiles) {
    const TempFolder dir("nfsu_test_fe_profiles");
    Career old = load_career(game_dir);
    old.new_game("MIATA", 1, 0);
    dir.write("alt.txt", old.save());

    Career career = load_career(game_dir);
    Profiles profiles(dir.path(), dir.file("alt.txt"));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_skip_prolog(true);
    flow.set_profiles(&profiles);
    flow.update(3000);
    using Screen = FrontEndFlow::Screen;
    check(flow.screen() == Screen::Profile && flow.player().package().name == "MU_UG_NewOrLoad_PC2.fng",
          "ohne Profil beginnt das Menü mit MU_UG_NewOrLoad_PC2");
    check(focused(flow.player()) == "NewProfile" && !shown(flow.player(), "Player_DATA_01"),
          "leere Liste: NEW DRIVER PROFILE gewählt, keine Zeilen");
    const PackagePlayer* bar = flow.bar();
    check(bar && shown(*bar, "Quit_text") && shown(*bar, "Next_text") && shown(*bar, "DeleteProfile_text") &&
              !shown(*bar, "Back_text") && !shown(*bar, "Customize_text") && !shown(*bar, "Default_text"),
          "Leiste: Quit, Next, Delete Profile");

    flow.press(MenuKey::Back);
    flow.press(MenuKey::Delete);
    check(flow.screen() == Screen::Profile && !flow.dialog(), "kein Zurück, ohne Auswahl nichts zu löschen");

    type(flow, "x");
    check(!flow.typing() && !flow.take_quit_request(), "Zeichen ohne offenes Feld gehen verloren");
    flow.press(MenuKey::Accept);
    check(flow.typing() && text(flow.player(), "NewProfile") == "|", "Annehmen öffnet die Namenseingabe");
    type(flow, "Mxx1");
    flow.press(MenuKey::Left);  // vor die 1
    flow.press(MenuKey::Back);  // Rücktaste, zweimal: beide x weg
    flow.press(MenuKey::Back);
    type(flow, "a");
    flow.update(1);
    check(flow.typing() && text(flow.player(), "NewProfile") == "Ma|",
          "Knopf zeigt den Text mit Schreibmarke vor der 1: " + text(flow.player(), "NewProfile"));
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::MainMenu && profiles.current() == "Ma1",
          "Name bestätigt: Hauptmenü mit Profil " + profiles.current());
    check(career.active() && career.car() == "MIATA", "erstes Profil hat die vorhandene Karriere");

    flow.press(MenuKey::Back);
    check(dialog_package(flow) == "GenericDialog.fng" && focused(*flow.dialog()) == "button2",
          "Zurück im Hauptmenü fragt nach, Cancel vorgewählt: " + dialog_package(flow));
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::MainMenu && !flow.dialog(), "Cancel bleibt angemeldet");
    flow.take_save_request();
    log_out(flow);
    check(flow.screen() == Screen::Profile && flow.take_save_request(), "OK meldet ab und will speichern");
    check(focused(flow.player()) == "menubar1" && text(flow.player(), "Player_DATA_01") == "Ma1",
          "Liste: erstes Profil gewählt");

    // Zweites Profil: leerer Stand, Belohnungsstrecken und -autos gesperrt.
    flow.press(MenuKey::Up);
    check(focused(flow.player()) == "NewProfile", "über der Liste liegt NEW DRIVER PROFILE");
    flow.press(MenuKey::Accept);
    type(flow, "Eva\r");
    check(flow.screen() == Screen::MainMenu && profiles.current() == "Eva" && !career.active() && career.cash() == 0,
          "neues Profil Eva beginnt ohne Karriere");
    flow.press(MenuKey::Accept);  // QUICK RACE
    flow.press(MenuKey::Accept);  // Circuit
    check(flow.screen() == Screen::CarSelect, "Autowahl");
    auto locked = [&] { return shown(flow.player(), "LockedIcon") || shown(flow.player(), "locked_icon"); };
    check(!locked(), "erstes Auto ist frei (+0xc58 == 0): " + flow.car());
    const std::string first = flow.car();
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::TrackSelect && career.track_unlocked(flow.track_id(), 0),
          "die Streckenwahl beginnt auf einer freien Strecke");
    const int open_track = flow.track_id();
    for (int i = 0; i < 20 && flow.track_id() != 1001; ++i) flow.press(MenuKey::Right);
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::TrackSelect && flow.track_id() == 1001, "Strecke 1001 ist am Anfang gesperrt");
    for (int i = 0; i < 20 && flow.track_id() != open_track; ++i) flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);  // Rennoptionen
    check(flow.take_race_request().has_value(), "ein neues Profil kann sofort ein Rennen fahren");
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::CarSelect, "zurück zur Autowahl");
    // The list holds the open cars only (0x4bc170) and ends on both sides (0x4bd0f0).
    flow.press(MenuKey::Left);
    check(flow.car() == first, "no car before the first one");
    int open = 1;
    for (std::string last = first; open < 100; ++open, last = flow.car()) {
        flow.press(MenuKey::Right);
        if (flow.car() == last) break;
        check(!locked() && flow.car() != "FOCUS", "open car: " + flow.car());
    }
    check(open == 8, "8 of the 20 cars are in the list: " + std::to_string(open));
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::MainMenu && !flow.dialog(), "zurück im Hauptmenü");

    // Eva beginnt eine Karriere, Wechsel zu Ma1 und zurück: jeder behält seinen Stand.
    flow.press(MenuKey::Up);  // GO UNDERGROUND
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgMenu && career.active(), "GO UNDERGROUND im neuen Profil");
    const float eva_cash = career.cash();
    flow.press(MenuKey::Back);
    set_part_choice(career.garage().rides["SKYLINE"], 30, 0x1234);
    log_out(flow);
    check(text(flow.player(), "Player_DATA_01") == "Eva" && text(flow.player(), "Player_DATA_02") == "Ma1",
          "zuletzt benutzt zuerst");
    flow.press(MenuKey::Down);
    flow.press(MenuKey::Accept);
    check(profiles.current() == "Ma1" && career.garage().rides.empty() && career.cash() == old.cash(),
          "Ma1 hat wieder seinen Stand");
    log_out(flow);
    flow.press(MenuKey::Down);
    flow.press(MenuKey::Accept);
    check(profiles.current() == "Eva" && career.cash() == eva_cash &&
              part_choice(career.garage().rides["SKYLINE"], 30) == 0x1234,
          "Eva auch (beim Abmelden gesichert)");

    // Doppelter Name, Abbruch, Löschen, Beenden.
    log_out(flow);
    flow.press(MenuKey::Up);
    flow.press(MenuKey::Accept);
    type(flow, "ma1\r");
    check(dialog_package(flow) == "GenericOKDialog.fng" && label(*flow.dialog(), "message_blurb") == kExists,
          "Profil gibt es schon");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::Profile && !flow.dialog() && label(flow.player(), "NewProfile") == kNewLabel,
          "Meldung zu, Knopf heißt wieder NEW DRIVER PROFILE");
    flow.press(MenuKey::Accept);
    type(flow, "ab\x1b");
    check(!flow.typing() && label(flow.player(), "NewProfile") == kNewLabel, "Escape bricht die Eingabe ab");
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Delete);
    flow.press(MenuKey::Quit);
    check(flow.typing() && !flow.dialog(), "beim Tippen weder Löschen noch Beenden");
    flow.press(MenuKey::Accept);
    check(!flow.typing() && profiles.names().size() == 2, "leerer Name legt nichts an");

    flow.press(MenuKey::Down);
    flow.press(MenuKey::Down);
    flow.press(MenuKey::Delete);
    check(dialog_package(flow) == "GenericDialog.fng" &&
              text(*flow.dialog(), "message_blurb").find("named Ma1?") != std::string::npos,
          "Löschfrage nennt das Profil");
    flow.press(MenuKey::Accept);
    check(profiles.names().size() == 2, "Cancel löscht nichts");
    flow.press(MenuKey::Delete);
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(profiles.names() == std::vector<std::string>{"Eva"} && !file_exists(profiles.save_path("Ma1")) &&
              !shown(flow.player(), "Player_DATA_02") && file_exists(dir.file("alt.txt")),
          "OK löscht Ma1, der alte Spielstand bleibt");

    flow.press(MenuKey::Quit);
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.take_quit_request() && !flow.take_quit_request(), "QUIT TO WINDOWS: ein Beendewunsch");
}

// Fünf Zeilen, darunter wird geblättert; bei 30 Profilen meldet das Original die Höchstzahl.
NFSU_TEST_DATA(frontend_profiles_list) {
    const TempFolder dir("nfsu_test_fe_profile_list");
    Career career = load_career(game_dir);
    for (int i = 0; i < int(kProfileLimit); ++i) Profiles(dir.path()).create("P" + std::to_string(i), career);
    // Neu angelegt steht vorn: P29, P28, ...
    Profiles profiles(dir.path());
    check(profiles.names().size() == kProfileLimit, "Liste auf der Platte hält 30 Namen");

    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);
    check(text(flow.player(), "Player_DATA_01") == "P29" && text(flow.player(), "Player_DATA_05") == "P25",
          "die ersten fünf");
    for (int i = 0; i < 6; ++i) flow.press(MenuKey::Down);
    check(focused(flow.player()) == "menubar5" && text(flow.player(), "Player_DATA_05") == "P23" &&
              text(flow.player(), "Player_DATA_01") == "P27",
          "unter der fünften Zeile rollt die Liste");
    for (int i = 0; i < 6; ++i) flow.press(MenuKey::Up);
    check(focused(flow.player()) == "menubar1" && text(flow.player(), "Player_DATA_01") == "P29", "und zurück");
    for (int i = 0; i < 40; ++i) flow.press(MenuKey::Down);
    check(text(flow.player(), "Player_DATA_05") == "P0", "unten ist Ende");
    for (int i = 0; i < 40; ++i) flow.press(MenuKey::Up);
    check(focused(flow.player()) == "NewProfile", "ganz oben NEW DRIVER PROFILE");
    flow.press(MenuKey::Accept);
    type(flow, "Neu\r");
    check(flow.dialog() && label(*flow.dialog(), "message_blurb") == kTooMany &&
              flow.screen() == FrontEndFlow::Screen::Profile,
          "Höchstzahl erreicht");
}

// Ohne set_profiles (Testschalter -career, -keys, Hintergrund) bleibt alles wie vorher.
NFSU_TEST_DATA(frontend_profiles_off) {
    Career career = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(nullptr);
    // Without a profile there is nothing to log out of: Escape asks about quitting.
    EscapeKey escape{flow};
    escape();
    check(flow.screen() == FrontEndFlow::Screen::MainMenu && flow.asking(), "Escape fragt");
    flow.press(MenuKey::Accept);  // vorgewählt ist Cancel
    check(!flow.dialog() && !flow.take_quit_request(), "Cancel bleibt");
    escape();
    escape();
    check(!flow.dialog() && !flow.take_quit_request(), "Escape in der Frage bleibt");
    escape();
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.take_quit_request(), "OK beendet");

    // Closing the window asks the same question, Cancel stays in the menu.
    check(flow.request_window_close(), "the window waits for the answer");
    check(flow.asking() && dialog_package(flow) == "GenericDialog.fng" && focused(*flow.dialog()) == "button2",
          "Fenster schließen fragt mit Cancel vorgewählt");
    flow.press(MenuKey::Accept);
    check(!flow.dialog() && !flow.take_quit_request(), "Cancel schließt nicht");
    check(flow.request_window_close(), "asked again");
    check(!flow.request_window_close(), "the second request while the question is open closes the window");
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.take_quit_request(), "OK beendet nach Fenster schließen");
}

// No state of the menu may swallow X, Alt+F4 or Cmd+Q: either the question opens or the program ends.
NFSU_TEST_DATA(frontend_window_close) {
    const TempFolder dir("nfsu_test_fe_close");
    Career career = load_career(game_dir);
    Profiles profiles(dir.path(), dir.file("alt.txt"));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);

    flow.press(MenuKey::Accept);
    type(flow, "Al");
    check(flow.typing(), "a name is being typed");
    check(flow.request_window_close() && flow.asking() && !flow.typing(), "the name is dropped, the question is open");
    check(!flow.request_window_close(), "the second request closes");
    flow.press(MenuKey::Back);
    check(!flow.dialog() && !flow.typing() && profiles.names().empty(), "Cancel goes back to the page, no profile");

    flow.show_notice(u"notice");
    check(flow.dialog() && !flow.request_window_close(), "over another window the program closes at once");
}

// Escape through the keyboard as in the game: one level back in a submenu, log out after a question in the main menu;
// quitting only on the profile screen with Q and OK.
NFSU_TEST_DATA(frontend_escape) {
    const TempFolder dir("nfsu_test_fe_escape");
    Career career = load_career(game_dir);
    Profiles profiles(dir.path(), dir.file("alt.txt"));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);
    flow.press(MenuKey::Accept);  // neues Profil
    type(flow, "Alex\r");
    check(flow.screen() == FrontEndFlow::Screen::MainMenu, "Hauptmenü");
    EscapeKey escape{flow};
    flow.press(MenuKey::Right);  // Quick Race
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::ModeSelect, "Untermenü");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::CarSelect, "Autowahl");
    escape();
    check(flow.screen() == FrontEndFlow::Screen::ModeSelect, "eine Ebene zurück");
    escape();
    check(flow.screen() == FrontEndFlow::Screen::MainMenu && !flow.dialog(), "Hauptmenü");
    escape();
    check(flow.asking() && !flow.take_quit_request(), "Frage statt Beenden");
    flow.press(MenuKey::Accept);  // vorgewählt ist Cancel
    check(!flow.dialog() && flow.screen() == FrontEndFlow::Screen::MainMenu, "Cancel bleibt");
    escape();
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::Profile, "OK meldet ab");
    escape();
    check(flow.screen() == FrontEndFlow::Screen::Profile && !flow.dialog(), "Profilseite hat kein Zurück");
    flow.press(MenuKey::Quit);
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.take_quit_request(), "Q und OK beenden");
}

// The title page of the start sequence (LS_Splash_PC.fng, 0x4df1d0 and 0x4df400) comes before the profile choice.
NFSU_TEST_DATA(frontend_splash_before_profiles) {
    using Screen = FrontEndFlow::Screen;
    const TempFolder dir("nfsu_test_fe_splash");
    Career career = load_career(game_dir);
    Profiles profiles(dir.path(), dir.file("none.txt"));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);
    flow.open_splash();
    flow.show_song({widen("Title"), widen("Artist"), widen("Album"), {}});
    check(flow.screen() == Screen::Splash && flow.player().package().name == "LS_Splash_PC.fng", "the title page");
    check(text(flow.player(), "VERSION_DATA") == "1.4.0" && !shown(flow.player(), "LicenseBlurb") &&
              !shown(flow.player(), "REGION_DATA"),
          "version of the original, no licence line and no region");
    check(!flow.bar(), "no bar");
    MenuPointer click{};
    click.inside = click.clicked = true;
    flow.update(4700);
    flow.press(MenuKey::Accept);
    flow.point(click, nullptr);
    check(flow.screen() == Screen::Splash && !flow.chyron() && flow.take_ui_sounds().empty(),
          "no key, no click and no song popup while the page fades in");
    flow.update(200);
    check(flow.chyron() != nullptr, "then the song popup starts");
    for (const MenuKey key : {MenuKey::Back, MenuKey::Down, MenuKey::Quit}) flow.press(key);
    check(flow.screen() == Screen::Splash && !flow.dialog() && flow.take_ui_sounds().empty(), "only Enter counts");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::Profile && flow.take_ui_sounds() == std::vector<UiSound>{UiSound::Select},
          "Enter leads to USER PROFILE, with one sound");

    flow.open_splash();
    flow.update(5000);
    flow.point(click, nullptr);
    check(flow.screen() == Screen::Profile, "so does a click anywhere");
}

NFSU_TEST_DATA(frontend_splash_waits) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.open_splash();
    for (int i = 0; i < 29; ++i) flow.update(1000);
    check(!flow.take_movie_request(), "29 s without a key: still the title page");
    flow.update(1100);
    const std::optional<MenuMovie> film = flow.take_movie_request();
    check(film && film->name == "e3_title" && film->splash, "after 30 s the title film again, then this page");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::MainMenu, "without profiles Enter leads to the main menu");
}

// One-time Driver Profile dialog of the main menu (Screen_MU_Main_PC::NotificationMessage 0x4b325a): Create
// Profile / Load Profile, Load preselected. The two white bars near the bottom right of the package stay visible
// (the original constructor does not touch them).
NFSU_TEST_DATA(frontend_driver_profile_dialog) {
    const TempFolder dir("nfsu_test_fe_profile_dialog");
    Career existing = load_career(game_dir);
    Profiles create(dir.path());
    check(create.create("Max", existing) == ProfileCreated::Ok, "profile Max created");
    Profiles profiles(dir.path());  // list has Max, no current profile
    Career career = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_profiles(&profiles);
    check(flow.screen() == Screen::Profile, "profile screen first");
    flow.show_driver_profile_prompt();
    check(dialog_package(flow) == "GenericDialog.fng" && text(*flow.dialog(), "message_blurb") == "Driver Profile" &&
              label(*flow.dialog(), "button1") == 0xc6ca43b1 && label(*flow.dialog(), "button2") == 0x6a9b74bd,
          "Driver Profile / Create Profile / Load Profile");
    check(focused(*flow.dialog()) == "button2", "Load Profile preselected");
    flow.press(MenuKey::Left);
    check(focused(*flow.dialog()) == "button1", "Left selects Create Profile");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::Profile && !flow.dialog() && focused(flow.player()) == "NewProfile",
          "Create Profile opens the profile page on NEW DRIVER PROFILE");
    flow.show_driver_profile_prompt();
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::Profile && !flow.dialog() && focused(flow.player()) == "menubar1" &&
              text(flow.player(), "Player_DATA_01") == "Max",
          "Load Profile opens the profile page on the existing profile");
    int bars = 0;
    for (size_t i = 0; i < flow.player().object_count(); ++i) {
        const ObjectState& s = flow.player().state(i);
        if (flow.player().package().objects[i].name == "White16x21" && s.visible) ++bars;
    }
    check(bars == 2, "the two white bars at the bottom right stay visible");
}
