// Split screen for two players: the menu path, two humans in the simulation, their HUDs, and the real program drawing
// both views.
#include "platform/os.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#ifndef _WIN32
#include <filesystem>
#endif

#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#ifdef _WIN32
#include "core/wide_text_win32.h"
#endif
#include "frontend/front_end_flow.h"
#include "game/player_input.h"
#include "game/race_simulation.h"
#include "gfx/device.h"
#include "hud/hud.h"
#include "hud/hud_model.h"
#include "platform/window.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

constexpr bool kHidden = false;  // Window: visible
enum class Key : bool { Up, Down };

void send(Window& window, int key, Key state) {
    window.inject_key(key, state == Key::Down);
}

// Mean difference of two pixel rows of a picture, per colour byte.
double row_difference(const std::string& bmp, int a, int b) {
    constexpr int kWidth = 640, kHeight = 480;
    int32_t offset = 0, stored = 0;
    int16_t bits = 0;
    std::memcpy(&offset, bmp.data() + 10, 4);
    std::memcpy(&stored, bmp.data() + 22, 4);
    std::memcpy(&bits, bmp.data() + 28, 2);
    const size_t pixel = size_t(bits) / 8, row = (size_t(kWidth) * pixel + 3) / 4 * 4;
    const auto at = [&](int y) { return size_t(offset) + size_t(stored < 0 ? y : kHeight - 1 - y) * row; };
    double sum = 0;
    for (int x = 0; x < kWidth; ++x)
        for (size_t c = 0; c < 3; ++c)
            sum += std::abs(int(uint8_t(bmp[at(a) + size_t(x) * pixel + c])) -
                            int(uint8_t(bmp[at(b) + size_t(x) * pixel + c])));
    return sum / (3.0 * kWidth);
}

}  // namespace

NFSU_TEST_DATA(split_screen_menu_takes_a_car_for_each_player) {
    using frontend::MenuKey;
    using frontend::Screen;
    frontend::FrontEndFlow flow = frontend::FrontEndFlow::load(game_dir);
    flow.update(3000);
    const auto press = [&](MenuKey key) {
        flow.press(key);
        flow.update(500);
    };
    press(MenuKey::Accept);  // QUICK RACE
    press(MenuKey::Up);      // the last button: SPLIT-SCREEN
    press(MenuKey::Accept);
    check(flow.screen() == Screen::ModeSelect, "split screen has its own mode page");
    press(MenuKey::Accept);  // circuit
    check(flow.screen() == Screen::CarSelect, "player 1 chooses a car");
    const std::string first = flow.car();
    press(MenuKey::Accept);
    check(flow.screen() == Screen::CarSelect && !flow.take_race_request(), "then player 2 chooses");
    press(MenuKey::Back);
    check(flow.screen() == Screen::CarSelect, "back returns to player 1");
    press(MenuKey::Accept);
    press(MenuKey::Right);
    const std::string second = flow.car();
    press(MenuKey::Accept);
    check(flow.screen() == Screen::TrackSelect, "both have a car, then the track");
    press(MenuKey::Accept);
    check(flow.screen() == Screen::RaceOptions, "and the race options");
    press(MenuKey::Accept);
    const std::optional<frontend::RaceRequest> request = flow.take_race_request();
    check(request && request->second, "the race has two players");
    check(request && request->car == first && request->second && request->second->car == second && first != second,
          "each with the chosen car: " + first + ", " + second);
}

NFSU_TEST_DATA(split_screen_players_drive_their_own_cars) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.player_car = "PEUGOT";
    setup.second_car = "PEUGOT";
    setup.opponent_cars = {"SKYLINE", "RX7"};  // no computer opponents on a split screen
    RaceSimulation sim(game_dir, setup);
    check(sim.humans() == 2 && sim.racer_count() == 2, "two humans and no computer opponents");
    const auto at = [&](size_t k) { return sim.racer(k).vehicle->position(); };
    const auto start0 = at(0), start1 = at(1);
    // Up is bound to the throttle of both, so it belongs to player 2.
    ControlBindings second = default_second_bindings();
    second.bind_key(GameAction::Throttle, 0, VK_UP);
    std::array<std::vector<KeyBinding>, 2> keys = split_screen_keys(default_bindings(), second);
    Window window("nfsu test split drive", 320, 240, kHidden);
    send(window, VK_UP, Key::Down);
    for (size_t p = 0; p < 2; ++p) {
        PlayerInput input;
        input.add_source(std::make_unique<KeyboardSource>(window, std::move(keys[p])));
        input.update();
        sim.set_player_controls(input.controls(), p);
    }
    for (int i = 0; i < 30 * 12; ++i) sim.update(1.0f / 30);
    const double moved0 = std::hypot(at(0).x - start0.x, at(0).y - start0.y);
    const double moved1 = std::hypot(at(1).x - start1.x, at(1).y - start1.y);
    check(moved1 > 50 && moved0 < 5,
          "only the car of player 2 drives: " + std::to_string(moved0) + " m, " + std::to_string(moved1) + " m");
    // Catch up (0x429b10): the one behind gets more power, the one ahead stays as it is.
    check(sim.racer(0).vehicle->power_scale() > 1 && sim.racer(1).vehicle->power_scale() == 1,
          "catch up helps the player behind");
}

// Player 2 gets Up for the throttle, the settings go through the text of nfsu.ini as in a restart, then the keys are
// pressed in a hidden window.
NFSU_TEST(split_screen_changed_key_belongs_to_player_two) {
    Settings changed;
    check(set_binding_key(changed.options, "bind2_throttle", 0, VK_UP), "a key of player 2 can be changed");
    Settings s;
    parse_settings(format_settings(changed), s);
    check(s.options.second_bindings == changed.options.second_bindings && s.options.bindings == default_bindings(),
          "saved and loaded, the table of player 1 is untouched");

    std::array<std::vector<KeyBinding>, 2> keys = split_screen_keys(s.options.bindings, s.options.second_bindings);
    Window window("nfsu test split keys", 320, 240, kHidden);
    PlayerInput players[2];
    for (size_t p = 0; p < 2; ++p) players[p].add_source(std::make_unique<KeyboardSource>(window, std::move(keys[p])));
    const auto throttle = [&](int key) {
        send(window, key, Key::Down);
        for (PlayerInput& p : players) p.update();
        send(window, key, Key::Up);
        return std::pair(players[0].controls().throttle, players[1].controls().throttle);
    };
    check(throttle(VK_UP) == std::pair(0.0f, 1.0f), "Up drives player 2 and no longer player 1");
    check(throttle('W') == std::pair(0.0f, 0.0f), "W is free");
    check(throttle(VK_NUMPAD8) == std::pair(1.0f, 0.0f), "player 1 keeps the second key");
}

NFSU_TEST(split_screen_hud_shows_the_map_to_player_one_only) {
    const hud::HudState state;
    hud::HudSettings top, bottom;
    top.split_player = 1;
    bottom.split_player = 2;
    check((hud::compute_hud_mask(state, top).lo & 1) != 0, "player 1 has the track map");
    check((hud::compute_hud_mask(state, bottom).lo & 1) == 0, "player 2 has none");
}

// The original has one map for both: it lies across the border, the whole track without turning, each player in a
// colour of their own.
NFSU_TEST_DATA(split_screen_map_shows_both_players_across_the_border) {
    hud::HudSettings settings;
    settings.split_player = 1;
    check(hud::choose_map_mode(settings) == 7, "the whole track (0x6f03e8)");
    settings.saved_map_mode = hud::kMapModeOff;
    check(hud::choose_map_mode(settings) == hud::kMapModeOff, "the map can be switched off");
    settings.saved_map_mode = 3;
    settings.drift = true;
    check(hud::choose_map_mode(settings) == 8, "drift (0x6f03f0)");
    settings.drift = false;
    settings.drag = true;
    check(hud::choose_map_mode(settings) == hud::kMapModeOff, "no map in the drag");

    const std::vector<frontend::FengPackage> packages = hud::load_ingame_packages(game_dir);
    const frontend::FengPackage* top = frontend::find_package(packages, "2PHudTop.fng");
    check(top != nullptr, "2PHudTop.fng is there");
    if (!top) return;
    const hud::HudScreen screen(*top);
    const int place = screen.find("track_map_placeholder");
    const float x = screen.world(place).origin_x + 320, y = screen.world(place).origin_y + 240;
    const float half_w = screen.data(place).f(frontend::data_offset::Size) / 2;
    const float half_h = screen.data(place).f(frontend::data_offset::Size + 1) / 2;
    check(x == 80 && y == 240 && half_w == 67 && half_h == 60, "134 x 120 on the border at the left");

    const hud::TrackMapView view({0, 0, 1000}, 7, x, y, half_w, half_h);
    hud::HudState state;
    state.has_start_line = true;
    state.start_x = 500;
    state.start_y = -500;
    state.cars = {{250, -250, 0, true, true, 1}, {750, -750, 0, false, false, 2}};
    float left = 640, top_edge = 480, right = 0, bottom = 0;
    for (const hud::MapVertex& v : view.map_polygon(state)) {
        left = std::min(left, v.x), right = std::max(right, v.x);
        top_edge = std::min(top_edge, v.y), bottom = std::max(bottom, v.y);
    }
    const auto near_to = [](float a, float b) { return std::abs(a - b) < 0.01f; };
    check(near_to(left, 13) && near_to(right, 147) && near_to(top_edge, 180) && near_to(bottom, 300),
          "the map fills the placeholder");
    const std::vector<hud::MapIcon> icons = view.icons(state);
    check(icons.size() == 3, "start line and both cars");
    if (icons.size() != 3) return;
    const auto center_y = [](const hud::MapIcon& icon) { return (icon.poly[0].y + icon.poly[2].y) / 2; };
    check(std::abs(center_y(icons[1]) - 210) < 0.1f && std::abs(center_y(icons[2]) - 270) < 0.1f,
          "each car at its place on the track");
    check(icons[1].bgr[0] == 0xac && icons[2].bgr[2] == 0xff, "player 1 blue, player 2 red");
}

// The real program, hidden: two views, player 1 above player 2. The border between them is a hard edge in the picture.
NFSU_TEST_DATA(split_screen_race_draws_both_views) {
    const TempFolder folder("nfsu_split");
    // Its own copy of the program: the log lies next to it, and other runs must not mix in.
#ifdef _WIN32
    const std::string exe = folder.file("nfsu.exe");
#else
    const std::string exe = folder.file("nfsu");
#endif
    std::filesystem::copy_file(NFSU_APP_EXE, system_path(exe));
    const std::string shot = folder.file("split.bmp");
    const std::string command =
        "\"" + exe + "\" -data \"" + game_dir +
        "\" -mode race -track 1001 -car PEUGOT -car2 SKYLINE -res 640x480 -autodrive -mute -background"
        " -fixed-dt 0.0333 -shot-at 6 -quit 60 -shot \"" +
        shot + "\"";
#ifdef _WIN32
    const int code = _wsystem(wide_from_utf8("\"" + command + "\"").c_str());  // cmd.exe strips the outer quotes
#else
    const int code = std::system(command.c_str());
#endif
    const std::string log = read_text_file(folder.file("nfsu.log")).value_or(std::string());
    if (log.find("CreateDevice fehlgeschlagen") != std::string::npos) throw NoDeviceError("nfsu got no device");
    const std::string picture = folder.read("split.bmp");
    check(code == 0 && picture.size() > 640 * 480 * 3, "the program draws the race and ends");
    if (picture.size() <= 640 * 480 * 3) return;
    const double seam = row_difference(picture, 239, 240);
    const double above = row_difference(picture, 238, 239);
    const double below = row_difference(picture, 240, 241);
    check(seam > 2 * (above > below ? above : below), "a hard edge in the middle: " + std::to_string(seam) +
                                                          " against " + std::to_string(above) + " and " +
                                                          std::to_string(below));
}

}  // namespace nfsu::test
