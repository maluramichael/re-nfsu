// Split screen for two players: the menu path, two humans in the simulation, their HUDs, and the real program drawing
// both views.
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>
#ifndef _WIN32
#include <filesystem>
#endif

#include "check.h"
#include "core/file.h"
#include "frontend/front_end_flow.h"
#include "game/race_simulation.h"
#include "gfx/device.h"
#include "hud/hud_model.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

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
    VehicleControls full;
    full.throttle = 1;
    sim.set_player_controls(VehicleControls{}, 0);
    sim.set_player_controls(full, 1);
    for (int i = 0; i < 30 * 12; ++i) sim.update(1.0f / 30);
    const double moved0 = std::hypot(at(0).x - start0.x, at(0).y - start0.y);
    const double moved1 = std::hypot(at(1).x - start1.x, at(1).y - start1.y);
    check(moved1 > 50 && moved0 < 5,
          "only the car of player 2 drives: " + std::to_string(moved0) + " m, " + std::to_string(moved1) + " m");
    // Catch up (0x429b10): the one behind gets more power, the one ahead stays as it is.
    check(sim.racer(0).vehicle->power_scale() > 1 && sim.racer(1).vehicle->power_scale() == 1,
          "catch up helps the player behind");
}

NFSU_TEST(split_screen_hud_shows_the_map_to_player_one_only) {
    const hud::HudState state;
    hud::HudSettings top, bottom;
    top.split_player = 1;
    bottom.split_player = 2;
    check((hud::compute_hud_mask(state, top).lo & 1) != 0, "player 1 has the track map");
    check((hud::compute_hud_mask(state, bottom).lo & 1) == 0, "player 2 has none");
}

// The real program, hidden: two views, player 1 above player 2. The border between them is a hard edge in the picture.
NFSU_TEST_DATA(split_screen_race_draws_both_views) {
    const TempFolder folder("nfsu_split");
    // Its own copy of the program: the log lies next to it, and other runs must not mix in.
#ifdef _WIN32
    const std::string exe = folder.file("nfsu.exe");
    CopyFileA(NFSU_APP_EXE, exe.c_str(), FALSE);
#else
    const std::string exe = folder.file("nfsu");
    std::filesystem::copy_file(NFSU_APP_EXE, exe);
#endif
    const std::string shot = folder.file("split.bmp");
    std::string line = "\"" + exe + "\" -data \"" + game_dir +
                       "\" -mode race -track 1001 -car PEUGOT -car2 SKYLINE -res 640x480 -autodrive -mute -background"
                       " -fixed-dt 0.0333 -shot-at 6 -quit 60 -shot \"" +
                       shot + "\"";
#ifdef _WIN32
    line = "\"" + line + "\"";  // cmd.exe strips the outer quotes
#endif
    const int code = std::system(line.c_str());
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
