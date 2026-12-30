// The menus with the mouse alone (frontend/menu_mouse.h, menu_bar.h, FrontEndFlow::point): every step here is a pixel
// of the window, turned into a point of the menu screen the way the program does it.
#include <cmath>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "config/settings.h"
#include "core/background.h"
#include "core/file.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "frontend/menu_bar.h"
#include "frontend/menu_mouse.h"
#include "frontend/pause_menu.h"
#include "game/career.h"
#include "game/profiles.h"
#include "platform/window.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

// Rectangles of the menu screen in the window: 1:1, twice as large, borders at the sides and above with odd factors.
constexpr ScreenRect kScreens[] = {
    {0, 0, 640, 480}, {0, 0, 1280, 960}, {240, 0, 1440, 1080}, {0, 40.5f, 1023, 767.25f}, {171.5f, 0, 1023, 767}};

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

std::vector<Font> english_fonts(const std::string& game_dir) {
    std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    for (const Font& f : load_fonts(ChunkFile::load(path_join(game_dir, "Global/GLOBALA.BUN")))) fonts.push_back(f);
    return fonts;
}

MouseState moved_to(int x, int y) {
    MouseState m;
    m.x = x;
    m.y = y;
    m.inside = m.moved = true;
    return m;
}

MouseState clicked_at(int x, int y) {
    MouseState m = moved_to(x, y);
    m.clicked = true;
    return m;
}

// A hand on the mouse. Target: FrontEndFlow or PauseMenu.
template <class Target>
class Hand {
public:
    Hand(Target& target, const std::string& game_dir, const LanguageTable& language)
        : target_(target), fonts_(english_fonts(game_dir)), language_(language) {}

    void use(const ScreenRect& screen) { screen_ = screen; }

    // Moves to a point of the menu screen and presses there.
    void at(float x, float y, bool click = true) {
        const int px = int(std::floor(screen_.x + (x + 320) * screen_.w / 640));
        const int py = int(std::floor(screen_.y + (y + 240) * screen_.h / 480));
        target_.point(menu_pointer(click ? clicked_at(px, py) : moved_to(px, py), screen_), &fonts_);
        target_.update(16);
    }

    bool on(const PackagePlayer* player, const std::string& name, bool click = true) {
        const MenuMouse measure({}, &fonts_, &language_);
        const std::optional<MenuRect> r =
            player ? measure.rect(*player, find_named(*player, name)) : std::optional<MenuRect>();
        check(r.has_value(), "\"" + name + "\" has a place on the screen");
        if (r) at((r->x0 + r->x1) * 0.5f, (r->y0 + r->y1) * 0.5f, click);
        return r.has_value();
    }
    void click(const std::string& name) { on(&target_.player(), name); }
    void hover(const std::string& name) { on(&target_.player(), name, false); }
    void bar(const std::string& name) { on(target_.bar(), name); }
    void dialog(const std::string& name) { on(target_.dialog(), name); }

private:
    Target& target_;
    std::vector<Font> fonts_;
    const LanguageTable& language_;
    ScreenRect screen_ = kScreens[0];
};

std::string focused(const PackagePlayer& p) {
    return p.focus() < 0 ? std::string() : p.package().objects[size_t(p.focus())].name;
}

void type(FrontEndFlow& flow, const std::string& text) {
    for (const char c : text) flow.type_char(c);
}

}  // namespace

NFSU_TEST(menu_mouse_pixels) {
    for (const ScreenRect& s : kScreens) {
        const std::string name = std::to_string(s.w) + "x" + std::to_string(s.h);
        const int width = int(s.x * 2 + s.w), height = int(s.y * 2 + s.h);
        int wrong = 0;
        for (int px = 0; px < width; ++px) {
            const MenuPointer p = menu_pointer(clicked_at(px, height / 2), s);
            // The renderer puts menu x on the pixel coordinate s.x + (x + 320) * s.w / 640 - 0.5.
            const float drawn = s.x + (p.x + 320) * s.w / 640 - 0.5f;
            const bool on_menu = float(px) + 0.5f >= s.x && float(px) + 0.5f <= s.x + s.w;
            if (std::fabs(drawn - float(px)) > 0.01f || p.inside != on_menu || p.clicked != on_menu) ++wrong;
        }
        for (int py = 0; py < height; ++py) {
            const MenuPointer p = menu_pointer(moved_to(width / 2, py), s);
            const float drawn = s.y + (p.y + 240) * s.h / 480 - 0.5f;
            const bool on_menu = float(py) + 0.5f >= s.y && float(py) + 0.5f <= s.y + s.h;
            if (std::fabs(drawn - float(py)) > 0.01f || p.inside != on_menu || p.clicked) ++wrong;
        }
        check(wrong == 0, name + ": every pixel leads to the point drawn there, the borders to none, wrong: " +
                              std::to_string(wrong));
    }
    MouseState outside = clicked_at(10, 10);
    outside.inside = false;
    check(!menu_pointer(outside, kScreens[0]).clicked, "outside the window nothing is clicked");
}

NFSU_TEST(menu_mouse_window_state) {
    set_background_mode();
    constexpr bool kShow = false;
    Window w("nfsu test mouse", 640, 480, kShow);
    check(!w.take_mouse().inside, "no mouse at the start");
    w.inject_click(100, 50);
    w.inject_mouse(101, 50);
    MouseState m = w.take_mouse();
    check(m.x == 101 && m.y == 50 && m.inside && m.moved && m.clicked, "a short click between two frames counts");
    m = w.take_mouse();
    check(m.inside && !m.moved && !m.clicked, "and counts once");
    w.inject_mouse(101, 50);
    check(!w.take_mouse().moved, "a resting pointer does not move");
    w.inject_mouse(640, 50);
    check(!w.take_mouse().inside, "the pixel behind the last one is outside");
}

namespace {

// OPTIONS, AUDIO and back.
void use_volumes(Hand<FrontEndFlow>& hand, const FrontEndFlow& flow, const Settings& settings) {
    hand.click("Audio");
    check(flow.screen() == Screen::OptionsList, "AUDIO clicked");
    const int before = settings.options.volume[2];
    hand.on(&flow.player(), "option_buttonL_03");
    check(settings.options.volume[2] < before, "minus of the third row turns the music down");
    const int down = settings.options.volume[2];
    hand.on(&flow.player(), "option_buttonR_03");
    check(settings.options.volume[2] > down, "plus turns it up");
    const int up = settings.options.volume[2];
    hand.at(110, -62);
    check(settings.options.volume[2] < up, "a click at the left end of the slider turns it down");
    hand.bar("Back_button");
    check(flow.screen() == Screen::Options, "back to the sections");
}

// OPTIONS, CONTROLLER, a key and the tab of the pad, back to the main menu.
void use_key_page(Hand<FrontEndFlow>& hand, FrontEndFlow& flow) {
    hand.click("Controller");
    hand.click("OptionName_1");
    check(flow.screen() == Screen::OptionsControls, "CONTROLLER, the keys");
    const PackagePlayer& keys = flow.player();
    const WorldTransform nitro = keys.world(find_named(keys, "Nitro_map"));
    hand.at(nitro.origin_x + 5, nitro.origin_y);
    check(flow.capturing(), "a click on a key waits for the new one");
    hand.at(0, 0);
    check(flow.capturing(), "the mouse does not become the key");
    flow.capture_key('X');
    check(!flow.capturing(), "a key ends it");
    hand.click("joypad_text");
    check(flow.options().joypad_tab(), "the tab of the pad");
    hand.bar("MultiButton");
    hand.bar("Back_button");
    hand.bar("Back_button");
    hand.bar("Back_button");
}

// QUIT of the bar.
void use_quit(Hand<FrontEndFlow>& hand, FrontEndFlow& flow) {
    hand.bar("Quit_button");
    check(flow.dialog() && focused(*flow.dialog()) == "button2", "QUIT asks, Cancel chosen");
    hand.dialog("button2");
    check(!flow.dialog() && !flow.take_quit_request(), "Cancel stays");
    hand.bar("Quit_button");
    hand.dialog("button1");
    check(flow.take_quit_request(), "OK ends the game");
}

}  // namespace

// The hint "[T] Play ... Tutorial" beside DRAG and DRIFT takes a click.
NFSU_TEST_DATA(menu_mouse_explainer) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.click("QuickRace");
    flow.update(3000);
    for (const auto& [button, field, movie] : {std::tuple{"Mode_3", "mouse_over_select_01", "eng_drag"},
                                               std::tuple{"Mode_4", "mouse_over_select_02", "drift"}}) {
        hand.hover(button);
        flow.update(3000);
        hand.on(&flow.player(), field);
        const std::optional<MenuMovie> played = flow.take_movie_request();
        check(played && played->name == movie, std::string("a click on the hint beside ") + button);
    }
}

NFSU_TEST_DATA(menu_mouse_main_menu_and_options) {
    Settings settings;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_settings(&settings);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    const std::string first = focused(flow.player());

    for (const ScreenRect& s : kScreens) {
        hand.use(s);
        hand.hover("Options");
        check(focused(flow.player()) == "Options" && flow.screen() == Screen::MainMenu, "hover selects and no more");
        hand.at(-300, 100);
        check(focused(flow.player()) == "Options" && flow.screen() == Screen::MainMenu, "a click beside does nothing");
        hand.click("QuickRace");
        check(flow.screen() == Screen::ModeSelect, "QUICK RACE clicked");
        hand.bar("Back_button");
        check(flow.screen() == Screen::MainMenu, "BACK of the bar");
        flow.update(3000);
    }

    // The pointer rests while the keyboard selects: it must not pull the selection back.
    hand.hover("Options");
    flow.press(MenuKey::Up);
    const std::string chosen = focused(flow.player());
    MenuPointer resting;
    resting.x = 200;
    resting.y = 26;
    resting.inside = true;
    flow.point(resting, nullptr);
    check(chosen != "Options" && focused(flow.player()) == chosen, "a resting pointer leaves the keyboard alone");

    hand.click("Options");
    check(flow.screen() == Screen::Options, "OPTIONS clicked");
    use_volumes(hand, flow, settings);

    hand.click("Display");
    check(flow.screen() == Screen::OptionsList, "DISPLAY clicked");
    hand.bar("Back_button");
    use_key_page(hand, flow);
    check(flow.screen() == Screen::MainMenu, "all the way back");

    use_quit(hand, flow);
    check(!first.empty(), "the menu starts with a selection");
}

NFSU_TEST_DATA(menu_mouse_trax) {
    Settings settings;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_settings(&settings);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.use(kScreens[1]);
    hand.click("Options");
    hand.click("EATrax");
    check(flow.screen() == Screen::OptionsTrax, "EA GAMES TRAX clicked");
    if (flow.screen() != Screen::OptionsTrax) return;
    const TraxScreen& trax = flow.options().trax();
    const SongList& songs = settings.options.songs;
    const auto on = [&](const char* object) { hand.on(&flow.player(), object); };

    on("Right_button_01");
    check(songs.random, "arrow beside the play mode: RANDOM");
    on("Left_button_01");
    check(!songs.random, "and back");

    const SongMode first = songs.entries[0].mode;
    on("Right_button_03");
    check(songs.entries[0].mode != first, "arrow of the chosen row switches the song");
    on("Left_button_03");
    check(songs.entries[0].mode == first, "the left one switches it back");

    flow.take_option_changes();
    on("TrackNumber_DATA_03");
    check(trax.selected() == 2 && flow.take_option_changes().preview == songs.entries[2].song,
          "a click on a row chooses it and plays the song");
    on("DOWN_scrolling_arrow");
    on("DOWN_scrolling_arrow");
    check(trax.selected() == 4, "the big arrow scrolls down");
    on("UP_scrolling_arrow");
    check(trax.selected() == 3, "and up");

    const int song = songs.entries[3].song;
    on("DOWN_scrolling_arrow01");
    check(songs.entries[4].song == song && trax.selected() == 4 && !trax.grabbed(), "the small arrow moves the song");
    on("UP_scrolling_arrow01");
    check(songs.entries[3].song == song && trax.selected() == 3, "and back");
    hand.bar("Back_button");
    check(flow.screen() == Screen::Options, "BACK of the bar");
}

NFSU_TEST_DATA(menu_mouse_profiles) {
    const nfsu::test::TempFolder dir("nfsu_test_mouse_profiles");
    Career career = load_career(game_dir);
    Profiles profiles(dir.path(), dir.file("none.txt"));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.set_skip_prolog(true);
    flow.set_profiles(&profiles);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.use(kScreens[3]);

    const auto log_out = [&] {
        hand.bar("Back_button");
        hand.dialog("button1");
        check(flow.screen() == Screen::Profile, "signed out by mouse");
    };
    for (const char* name : {"Ann", "Bob", "Cid", "Dan", "Eve", "Fay"}) {
        hand.click("NewProfile");
        check(flow.typing(), "NEW DRIVER PROFILE clicked: the name is asked");
        type(flow, name);
        hand.bar("Next_button");
        check(flow.screen() == Screen::MainMenu && profiles.current() == name, std::string("NEXT takes ") + name);
        log_out();
    }
    hand.click("NewProfile");
    type(flow, "Gus");
    hand.at(0, -230);
    check(!flow.typing() && profiles.names().size() == 6, "a click elsewhere drops the name");

    for (int i = 0; i < 6; ++i) hand.click("mouse_over_U");
    hand.on(&flow.player(), "menubar2", false);
    check(focused(flow.player()) == "menubar2" && flow.screen() == Screen::Profile, "hover selects a row");
    const std::string second = profiles.names()[1];
    hand.bar("MultiButton");
    check(flow.dialog() != nullptr, "DELETE PROFILE asks");
    hand.dialog("button1");
    check(profiles.names().size() == 5 && profiles.names()[1] != second, "and deletes the selected one");
    hand.click("menubar1");
    check(flow.screen() == Screen::MainMenu && profiles.current() == profiles.names()[0], "a click loads the profile");
}

// OPTIONS, SAVE/LOAD: a save game by mouse, the name from the keyboard.
NFSU_TEST_DATA(menu_mouse_save_games) {
    const nfsu::test::TempFolder dir("nfsu_test_mouse_saves");
    Settings settings;
    Career career = load_career(game_dir);
    Profiles profiles(dir.path(), dir.file("none.txt"));
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_settings(&settings);
    flow.set_career(&career);
    flow.set_skip_prolog(true);
    flow.set_profiles(&profiles);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.use(kScreens[4]);
    hand.click("NewProfile");
    type(flow, "Ann");
    hand.bar("Next_button");

    hand.click("Options");
    hand.click("SavingOptions");
    hand.click("OptionName_1");
    check(flow.screen() == Screen::LoadSave && flow.load_save().saving(), "SAVE/LOAD, the first row saves");
    if (flow.screen() != Screen::LoadSave) return;
    hand.hover("Save_03");
    check(flow.load_save().selected() == 2 && !flow.typing(), "hover chooses a row");
    hand.click("Save_03");
    check(flow.typing(), "a click asks for the name");
    type(flow, "Mouse");
    hand.hover("Save_05");
    check(flow.load_save().selected() == 2, "the row stays while the name is typed");
    hand.bar("Next_button");
    check(!flow.typing() && profiles.slot(2) && profiles.slot(2)->name == "Mouse", "NEXT saves");
    hand.click("Save_03");
    check(flow.dialog() != nullptr, "a used row asks first");
    hand.dialog("button2");
    hand.bar("Back_button");
    check(flow.screen() == Screen::OptionsList, "BACK of the bar");
}

NFSU_TEST_DATA(menu_mouse_garage) {
    Career career = load_career(game_dir);
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.use(kScreens[2]);
    const auto page = [&] { return flow.player().package().name; };

    hand.click("Customize");
    check(flow.screen() == Screen::RideSelect, "CUSTOMIZE RIDE clicked");
    const std::string car = flow.car();
    hand.click("mouse_over_R");
    check(flow.car() != car, "arrow: next car");
    hand.click("mouse_over_L");
    check(flow.car() == car, "arrow: back again");
    hand.click("mouse_over_select");
    check(flow.screen() == Screen::Garage && page() == "MU_Garage.fng", "the picture opens the garage");
    if (flow.screen() != Screen::Garage) return;
    hand.click("mouse_over_select");
    check(flow.garage().index() == 0 && page() != "MU_Garage.fng", "into Visual");

    // Along the list to the page with the paint, then its first area.
    const std::string visual = page();
    for (int i = 0; i < 12 && page() != "PC_ColorPicker.fng"; ++i) {
        for (int k = 0; k < i; ++k) hand.click("mouse_over_R");
        hand.click("mouse_over_select");
        if (page() == "MU_GaragePaintMod.fng") hand.click("mouse_over_select");
        while (page() != "PC_ColorPicker.fng" && page() != visual && flow.screen() == Screen::Garage)
            hand.bar("Back_button");
        for (int k = 0; k < i && page() == visual; ++k) hand.click("mouse_over_L");
    }
    check(page() == "PC_ColorPicker.fng", "the colour picker by mouse alone: " + page());
    if (page() != "PC_ColorPicker.fng") return;
    const ShopItem* before = flow.garage().selected();
    hand.click("ColorElement_4");
    const ShopItem* fourth = flow.garage().selected();
    check(fourth && fourth != before, "a click on a colour selects it");
    hand.click("Colorpick_Arrow_R");
    check(flow.garage().selected() && flow.garage().selected() != fourth, "arrow beside the colour");
    hand.click("Colorpick_Arrow_L");
    check(flow.garage().selected() == fourth, "and back");
    hand.click("color_select_button");
    check(flow.dialog() != nullptr, "the button asks for the paint");
    hand.dialog("button1");
    check(!career.garage().rides[flow.garage().car()].empty(), "OK paints the car");
    for (int i = 0; i < 8 && flow.screen() == Screen::Garage; ++i) hand.bar("Back_button");
    check(flow.screen() == Screen::RideSelect, "BACK leaves the garage");
}

NFSU_TEST_DATA(menu_mouse_race_map) {
    Career career = load_career(game_dir);
    career.new_game("MIATA", 1, 0);
    for (uint32_t id = 1; id < 12; ++id)
        if (career.event(id)) career.start_event(id), career.win_event(id, 1);
    career.refresh_open_events();
    career.award_task_magazines();
    while (career.new_magazine() >= 0) career.magazine_shown(career.new_magazine());
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.use(kScreens[4]);

    hand.click("UndergroundMode");
    check(flow.screen() == Screen::UgMenu, "GO UNDERGROUND clicked");
    const std::string map = focused(flow.player());
    hand.click(map);
    check(flow.screen() == Screen::UgMap, "RACE MAP clicked");
    if (flow.screen() != Screen::UgMap) return;
    const uint32_t event = flow.map_event();
    hand.click("mouse_over_R");
    const uint32_t other = flow.map_event();
    check(career.open_events().size() < 2 || other != event, "arrow: another event");
    hand.click("mouse_over_L");
    check(flow.map_event() == event, "arrow: back to the first");
    hand.click("mouse_over_select");
    check(flow.screen() == Screen::UgBriefing, "the picture opens the event");
    hand.bar("Back_button");
    check(flow.screen() == Screen::UgMap, "BACK to the map");
    hand.bar("Next_button");
    check(flow.screen() == Screen::UgBriefing, "NEXT opens it too");
    hand.bar("Next_button");
    check(flow.take_career_start().has_value(), "and starts the race");
}

NFSU_TEST_DATA(menu_mouse_reward) {
    Career career = load_career(game_dir);
    career.new_game("MIATA", 1, 0);
    for (uint32_t id = 1; id < 16; ++id)
        if (career.event(id)) career.start_event(id), career.win_event(id, 1);
    while (career.new_magazine() >= 0) career.magazine_shown(career.new_magazine());
    career.set_pending_reward(15);  // Samantha gives a hood away
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.use(kScreens[2]);
    hand.click("UndergroundMode");
    check(flow.screen() == Screen::UgReward, "the reward screen comes first");
    if (flow.screen() != Screen::UgReward) return;
    hand.click("mouse_over_R");
    check(flow.reward().intro() && flow.reward().index() == 0, "the text is still up, the arrow does nothing");
    hand.click("mouse_over_select");
    check(!flow.reward().intro(), "a click takes the text away");
    hand.click("mouse_over_R");
    check(flow.reward().index() == 1, "arrow: next part");
    hand.click("mouse_over_select");
    hand.dialog("button1");
    check(flow.screen() != Screen::UgReward && career.pending_reward() == 0, "OK takes it");
}

NFSU_TEST_DATA(menu_mouse_pause) {
    Settings settings;
    const LanguageTable language = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    PauseMenu menu(PauseMenu::load_packages(game_dir), language, settings, {});
    menu.open();
    menu.update(1000);
    Hand<PauseMenu> hand(menu, game_dir, language);
    hand.use(kScreens[3]);
    hand.click("OptionName_3");
    check(menu.player().package().name == "MU_PauseOptionsSelector.fng", "OPTIONS clicked");
    hand.bar("Back_button");
    hand.bar("Quit_button");
    check(menu.dialog() && focused(*menu.dialog()) == "button2", "QUIT asks");
    hand.dialog("button2");
    check(!menu.dialog() && menu.take_action() == PauseAction::None, "Cancel stays in the pause");
    hand.bar("Quit_button");
    hand.dialog("button1");
    check(menu.take_action() == PauseAction::Quit, "OK ends the game");
    hand.click("OptionName_1");
    check(menu.take_action() == PauseAction::Resume, "RESUME clicked");
}

// Quick race by mouse alone: car, track, the arrows of the options, Accept.
NFSU_TEST_DATA(menu_mouse_race_options) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Hand hand(flow, game_dir, flow.language());
    flow.update(3000);
    hand.click("QuickRace");
    hand.click("Mode_1");
    hand.bar("Next_button");
    check(flow.screen() == Screen::TrackSelect, "NEXT leads from the car to the track");
    const int first = flow.track_id();
    hand.click("mouse_over_R");
    check(flow.track_id() != first, "the arrow changes the track");
    hand.click("mouse_over_select");
    check(flow.screen() == Screen::RaceOptions, "a click on the track leads to the options");
    flow.update(1000);
    const QuickRaceOptions& o = flow.quick_race().of(RaceMode::Circuit);
    hand.click("option1_arrow_R_button");
    check(o.laps == 3 && focused(flow.player()) == "Option1Text", "one lap more");
    hand.click("option3_arrow_L_button");
    check(o.traffic == 0 && focused(flow.player()) == "Option3Text", "less traffic, its row is chosen");
    hand.hover("option4_arrow_R_button");
    check(o.skill == 1 && focused(flow.player()) == "Option4Text", "hovering only chooses the row");
    hand.bar("Next_button");
    const auto r = flow.take_race_request();
    check(r && r->options.laps == 3 && r->options.traffic == 0, "NEXT starts the race");
}

// PLAY ONLINE by mouse alone: a game to host with its settings, and one from the list.
NFSU_TEST_DATA(menu_mouse_online) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Hand hand(flow, game_dir, flow.language());
    flow.update(3000);
    hand.click("Online");
    check(flow.screen() == Screen::OnlineMenu, "PLAY ONLINE clicked");
    flow.update(3000);
    hand.click("RankedGame");
    check(flow.screen() == Screen::OnlineModes, "Create Game clicked");
    flow.update(3000);
    hand.click("RoomName_DATA03");
    std::vector<OnlineRequest> asked = flow.online().take_requests();
    check(asked.size() == 1 && asked[0].race.mode == RaceMode::Drag, "the third mode is drag");
    flow.update(3000);
    hand.click("mouse_over_R_01");
    asked = flow.online().take_requests();
    check(asked.size() == 1 && asked[0].kind == OnlineRequest::Kind::Change, "the arrow changes the track");
    hand.click("CancelGameTitle");
    asked = flow.online().take_requests();
    check(asked.size() == 1 && asked[0].kind == OnlineRequest::Kind::Leave, "Cancel clicked");
    hand.bar("Back_button");
    check(flow.screen() == Screen::OnlineMenu, "BACK of the bar");

    flow.update(3000);
    hand.click("UnrankGame");
    OnlineView view;
    view.games = {{1, "First", RaceMode::Circuit, 1, 4, true}, {2, "Second", RaceMode::Drag, 1, 4, false}};
    flow.online().set_view(view);
    flow.update(3000);
    hand.click("HighLight_02");
    asked = flow.online().take_requests();
    check(asked.size() == 1 && asked[0].kind == OnlineRequest::Kind::Join && asked[0].game == 2, "second game joined");
}

// The performance page of the quick race: a click looks at a level, a second one takes it over the brands. The fitted
// level takes no click.
NFSU_TEST_DATA(menu_mouse_quick_race_parts) {
    Career career(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
    career.win_event(113, 1);  // CUSTOMIZE RIDE offers every level
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.update(3000);
    for (const MenuKey key : {MenuKey::Accept, MenuKey::Accept, MenuKey::Customize, MenuKey::Right, MenuKey::Accept})
        flow.press(key);
    Hand<FrontEndFlow> hand(flow, game_dir, flow.language());
    hand.click("Upgrade_2_5");
    check(flow.screen() == Screen::Tuning && flow.levels()[kTurboPath] == 0, "the first click looks at the turbo");
    hand.click("Upgrade_2_5");
    check(flow.screen() == Screen::TuningBrand, "the second one leads to the brands");
    hand.click("mouse_over_select");
    hand.dialog("button1");
    check(flow.screen() == Screen::Tuning && flow.levels()[kTurboPath] == 2, "OK fits it");
    hand.click("Upgrade_2_5");
    check(flow.screen() == Screen::Tuning && !flow.dialog(), "a click on the fitted level does nothing");
}

// Graphics pages by mouse: the original rows, plus/minus buttons and on/off rows.
NFSU_TEST_DATA(menu_mouse_graphics) {
    Settings settings;
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.set_settings(&settings);
    flow.update(3000);
    Hand hand(flow, game_dir, flow.language());
    hand.click("Options");
    hand.click("Display");
    hand.click("OptionName_4");
    check(flow.screen() == Screen::OptionsGraphics && flow.player().package().name == "PC_graphics.fng",
          "Configure Graphics Card clicked");
    hand.click("cardetail_minus_button");
    check(settings.graphics == graphics_preset(1), "minus on Details lowers the preset");
    hand.click("cardetail_plus_button");
    check(settings.graphics == graphics_preset(2), "plus raises it again");
    hand.click("Customize");
    check(flow.screen() == Screen::OptionsGraphicsCustomize &&
              flow.player().package().name == "PC_customize_graphics.fng",
          "Customize Display Settings clicked");
    hand.click("Carenvmap_minus_button");
    check(settings.graphics.car_reflection == 1, "minus of Car Reflection Update Rate lowers it");
    hand.click("car_headlight_option");
    check(settings.graphics.headlights == 0, "click on Car Headlight switches it off");
    hand.bar("Back_button");
    check(flow.screen() == Screen::OptionsGraphics, "BACK returns to PC_graphics.fng");
}
