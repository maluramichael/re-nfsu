// Unique parts and the movies of the career menu: what TJ and Samantha offer after each event, the way through their
// screens with the menu keys, the order of reward, movie and hub, and the movie before the first visit of the garage.
#include <algorithm>
#include <array>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "audio/speech.h"
#include "autopilot/menu_pilot.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/career_race.h"
#include "game/career_run.h"
#include "game/livery_shop.h"
#include "game/race_simulation.h"
#include "game/reward_parts.h"
#include "media/movie_names.h"
#include "scene/car_model.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

void press(FrontEndFlow& flow, std::initializer_list<MenuKey> keys) {
    for (const MenuKey k : keys) {
        flow.press(k);
        flow.update(300);
    }
}

std::u16string text_of(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).has_text ? p.state(size_t(o)).text : std::u16string();
}

bool shown(const PackagePlayer& p, const char* name) {
    const int o = find_named(p, name);
    return o >= 0 && p.state(size_t(o)).visible;
}

// The state after a race that the app leaves behind (app/post_race.cpp).
void win(Career& c, uint32_t id) {
    c.start_event(id);
    c.win_event(id, 1);
    if (reward_giver(*c.event(id)) != RewardGiver::None) c.set_pending_reward(id);
}

struct Rewards {
    Career career;
    FrontEndFlow flow;
    explicit Rewards(const std::string& game_dir, const char* car = "GOLF")
        : career(load_career(game_dir)), flow(FrontEndFlow::load(game_dir)) {
        career.new_game(car, 1, 9500);
        flow.set_career(&career);
    }
    // Through the text, then the part steps to the right, and OK in the question.
    void choose(int steps) {
        press(flow, {MenuKey::Accept});
        for (int i = 0; i < steps; ++i) press(flow, {MenuKey::Right});
        press(flow, {MenuKey::Accept, MenuKey::Accept});
    }
    std::vector<std::string> cues() { return flow.take_speech_cues(); }
};

bool has(const std::vector<std::string>& list, const std::string& s) {
    return std::find(list.begin(), list.end(), s) != list.end();
}

}  // namespace

NFSU_TEST_DATA(reward_offers) {
    Career c = load_career(game_dir);
    c.new_game("GOLF", 1, 9500);
    std::string junkman, samantha;
    for (uint32_t id = 0; id < 200; ++id) {
        const CareerEvent* e = c.event(id);
        if (!e) continue;
        if (reward_giver(*e) == RewardGiver::Junkman) junkman += std::to_string(id) + " ";
        if (reward_giver(*e) == RewardGiver::Samantha) samantha += std::to_string(id) + " ";
    }
    check(junkman == "7 26 97 ", "TJ after the events " + junkman);
    check(samantha == "15 47 68 77 111 ", "Samantha after the events " + samantha);

    check(junkman_offers(c).empty(), "nothing before the first event with a part");
    win(c, 7);
    check(junkman_offers(c) == std::vector<int>({2, 6, 7}), "event 7: engine, transmission, tires");
    c.take_junkman(6);
    win(c, 26);
    check(junkman_offers(c) == std::vector<int>({8, 2, 7, 3, 5}), "event 26: the two left over, brakes, turbo, ECU");

    // The parts of level 4 for every car.
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const auto expect = [&](const std::string& car, uint32_t event, int slot, size_t count) {
        const auto shop = flow.garage().make_shop(c, car);
        const std::vector<BodyOffer> offers = samantha_offers(*shop, *c.event(event));
        const bool slots = std::all_of(offers.begin(), offers.end(),
                                       [&](const BodyOffer& o) { return o.part->slot == slot && o.icon != 0; });
        check(offers.size() == count && slots && reward_slot(*c.event(event)) == slot,
              car + ", event " + std::to_string(event) + ": " + std::to_string(offers.size()) + " parts");
        for (const BodyOffer& o : offers) {
            CarOptions options;
            options.parts = with_reward_part(*shop, *o.part);
            const CarAssembly a = assemble_car(CarCatalog(game_dir), car, options);
            check(!a.solids.empty(), car + " can be built with " + o.part->name);
        }
    };
    expect("GOLF", 15, 8, 3);
    expect("GOLF", 47, 17, 5);
    expect("GOLF", 68, 31, 10);
    expect("GOLF", 111, 6, 2);
    expect("MIATA", 77, 11, 3);
}

NFSU_TEST_DATA(reward_junkman_screen) {
    Rewards r(game_dir);
    win(r.career, 7);
    r.flow.open_underground_menu();
    r.flow.update(3000);
    check(r.flow.screen() == Screen::UgReward && r.flow.player().package().name == "MU_UG_JunkmanGiveth.fng",
          "after event 7 comes TJ's screen, not the hub");
    if (r.flow.screen() != Screen::UgReward) return;
    check(has(r.cues(), "junkman 7") && r.flow.shown_car() == "GOLF", "TJ speaks, the career car is shown");
    r.flow.take_ui_sounds();
    press(r.flow, {MenuKey::Right, MenuKey::Back});
    check(r.flow.reward().index() == 0 && r.flow.reward().intro() && r.flow.take_ui_sounds().empty(),
          "the text is up: the row stands still, there is no way back");
    press(r.flow, {MenuKey::Accept});
    check(!r.flow.reward().intro() && !shown(r.flow.player(), "blue_menu_backing") && !r.flow.dialog(),
          "Accept takes the text away");
    const std::u16string first = text_of(r.flow.player(), "JunkmanUpgradeName");
    press(r.flow, {MenuKey::Left});
    check(r.flow.reward().index() == 0, "the row does not wrap");
    press(r.flow, {MenuKey::Right});
    check(r.flow.reward().path() == 6 && !first.empty() && text_of(r.flow.player(), "JunkmanUpgradeName") != first,
          "one to the right: the transmission with its name");
    press(r.flow, {MenuKey::Accept});
    check(r.flow.asking() && r.flow.dialog() && r.flow.dialog()->focus() == find_named(*r.flow.dialog(), "button1"),
          "the question stands on OK");
    press(r.flow, {MenuKey::Right, MenuKey::Accept});
    check(r.flow.screen() == Screen::UgReward && !r.career.junkman()[6], "Cancel keeps choosing");

    // Closing the game here must not cost the part.
    Career again = load_career(game_dir);
    check(again.load(r.career.save()) && again.pending_reward() == 7, "the open choice is in the save game");

    r.flow.take_save_request();
    press(r.flow, {MenuKey::Accept, MenuKey::Accept});
    check(r.flow.screen() == Screen::UgMenu && r.career.junkman()[6] && !r.career.junkman()[2] &&
              r.career.pending_reward() == 0 && r.flow.take_save_request(),
          "OK: one part, saved, on to the hub");
    check(again.load(r.career.save()) && again.junkman() == r.career.junkman(), "the part is in the save game");
    r.flow.open_underground_menu();
    check(r.flow.screen() == Screen::UgMenu, "one part per event");

    // The part drives: the player's car gets it on top of the installed levels, and with it every car of the race.
    const std::vector<CarPreset> presets =
        load_car_presets(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    const CareerEvent& e = *r.career.event(1);
    const CareerRun run(e, 1, career_entrants(e, r.career.car(), presets));
    const RaceSetup setup = career_race_setup(run, r.career.levels(), r.career.junkman());
    check(setup.upgrades.has_value() && setup.upgrades->junkman[6], "the race setup has the part");
    std::array<bool, 11> engine{};
    engine[2] = true;
    const RaceSimulation with(game_dir, career_race_setup(run, r.career.levels(), engine)),
        without(game_dir, career_race_setup(run, r.career.levels()));
    check(with.racer(0).vehicle->info().effective_torque()[4] > without.racer(0).vehicle->info().effective_torque()[4],
          "a car without other parts is stronger with the engine part");
}

NFSU_TEST_DATA(reward_samantha_screen) {
    Rewards r(game_dir);
    set_part_choice(r.career.garage().career, vinyl_layer_slot(0), string_hash("CUSTOM1"));
    win(r.career, 15);
    r.flow.open_underground_menu();
    r.flow.update(3000);
    check(r.flow.screen() == Screen::UgReward && r.flow.player().package().name == "MU_UG_SamanthaGiveth.fng" &&
              has(r.cues(), "samantha 15"),
          "after event 15 comes Samantha's screen");
    if (r.flow.screen() != Screen::UgReward) return;
    const uint8_t hood = uint8_t(CarSlot::Hood);
    check(part_choice(r.flow.shown_parts(), hood) == r.flow.reward().part()->part_hash &&
              part_choice(r.career.garage().career, hood) == 0,
          "the marked hood is on the shown car only");
    r.choose(1);
    const uint32_t taken = part_choice(r.career.garage().career, hood);
    check(r.flow.screen() != Screen::UgReward && taken && r.career.garage().owned.count(Garage::owned_key(hood, taken)),
          "the second hood is owned and fitted");
    r.flow.open_career_garage();
    press(r.flow, {MenuKey::Accept, MenuKey::Accept, MenuKey::Right, MenuKey::Right, MenuKey::Right, MenuKey::Right,
                   MenuKey::Accept});
    const ShopItem* item = r.flow.garage().selected();
    check(item && item->level == 4 && item->choice == taken, "the garage lists it among the hoods");

    // A vinyl replaces what is there and shows up in the garage as an owned one.
    win(r.career, 68);
    r.flow.open_underground_menu();
    r.flow.update(3000);
    r.choose(2);
    const CarPartChoices& now = r.career.garage().career;
    check(part_choice(now, vinyl_layer_slot(0)) == 0 &&
              part_choice(now, vinyl_layer_slot(kVinylMenuLayers - 1)) == string_hash("CUSTOM4"),
          "the third vinyl is on the car, the old one is gone");
}

NFSU_TEST_DATA(reward_wide_body) {
    Rewards r(game_dir);
    r.flow.open_career_garage();
    press(r.flow, {MenuKey::Accept, MenuKey::Accept});
    // The list stops at its last entry.
    const auto to_last = [&] {
        for (int i = 0; i < 8; ++i) press(r.flow, {MenuKey::Right});
    };
    to_last();
    check(r.flow.garage().index() == 5, "no entry for wide bodies without one");

    win(r.career, 111);
    r.flow.open_underground_menu();
    r.flow.update(3000);
    check(r.flow.screen() == Screen::UgReward, "Samantha after event 111");
    r.flow.take_movie_request();
    r.choose(0);
    const auto movie = r.flow.take_movie_request();
    check(movie && movie->name == "16_RES" && !movie->garage && r.flow.screen() != Screen::UgReward,
          "the movie of the event comes after the choice, then the hub");
    const uint8_t slot = uint8_t(CarSlot::WideBody);
    check(part_choice(r.career.garage().career, slot) != 0, "the wide body is on the car");

    r.flow.open_career_garage();
    press(r.flow, {MenuKey::Accept, MenuKey::Accept});
    r.flow.take_ui_sounds();
    press(r.flow, {MenuKey::Accept});
    const std::vector<UiSound> sounds = r.flow.take_ui_sounds();
    check(!r.flow.garage().selected() && shown(r.flow.player(), "LockedIcon") && sounds.size() == 1 &&
              sounds[0] == UiSound::Refused,
          "bumpers are locked under a wide body");
    to_last();
    press(r.flow, {MenuKey::Accept});
    const ShopItem* kit = r.flow.garage().selected();
    check(kit && kit->level == 4, "the seventh entry lists it, on the installed one");
    press(r.flow, {MenuKey::Left, MenuKey::Accept});
    check(part_choice(r.career.garage().career, slot) == 0, "the first entry takes it off");
    press(r.flow, {MenuKey::Back});
    for (int i = 0; i < 8; ++i) press(r.flow, {MenuKey::Left});
    press(r.flow, {MenuKey::Accept});
    check(r.flow.garage().selected() != nullptr, "bumpers are open again");
}

NFSU_TEST_DATA(career_story_movies) {
    // Where the original plays them: before and after which event, after the reward and before the first garage visit.
    const Career c = load_career(game_dir);
    std::string before, won, lost;
    for (uint32_t id = 0; id < 200; ++id) {
        const CareerEvent* e = c.event(id);
        if (!e) continue;
        if (!e->movie_before.empty()) before += std::to_string(id) + ":" + e->movie_before + " ";
        if (!e->movie_won.empty()) won += std::to_string(id) + ":" + e->movie_won + " ";
        if (!e->movie_lost.empty()) lost += std::to_string(id) + ":" + e->movie_lost + " ";
    }
    std::printf("     before %s\n     won %s\n     lost %s\n", before.c_str(), won.c_str(), lost.c_str());
    check(before.find("0:01_DAY ") == 0 && before.find("112:08_EDD ") != std::string::npos, "movies before events");
    check(won.find("0:02_FAN ") == 0 && won.find("16:07_GOD ") != std::string::npos &&
              won.find("111:16_RES ") != std::string::npos && won.find("113:19_FIN ") != std::string::npos,
          "movies after won events");
}

NFSU_TEST_DATA(career_garage_movie) {
    const auto on_disk = [&](const std::string& name) {
        for (const GameLanguage& language : game_languages())
            for (const std::string& n : media::movie_name_candidates(name, language))
                if (file_exists(path_join(path_join(game_dir, "Movies"), n + ".mad"))) return true;
        return false;
    };
    check(on_disk("04_GUM_S") && on_disk("02_FAN_S") && on_disk("02_FAN_E"), "garage movie and both prologue movies");

    Rewards r(game_dir);
    r.flow.open_underground_menu();
    r.flow.update(3000);
    const int customize = find_named(r.flow.player(), "CUSTOMIZE");
    const auto visit = [&] {
        for (int i = 0; i < 6 && r.flow.player().focus() != customize; ++i) press(r.flow, {MenuKey::Down});
        press(r.flow, {MenuKey::Accept});
        return r.flow.take_movie_request();
    };
    const auto movie = visit();
    check(movie && movie->name == "04_GUM_S" && movie->garage && r.flow.screen() == Screen::Garage &&
              r.flow.take_save_request(),
          "the first visit of the garage begins with its movie");
    press(r.flow, {MenuKey::Back});
    check(!visit() && r.flow.screen() == Screen::Garage, "the second goes straight in");
    Career again = load_career(game_dir);
    check(again.load(r.career.save()) && again.garage_movie_seen(), "remembered in the save game");
    again.begin_prolog();
    check(!again.garage_movie_seen(), "a new career plays it again");
}

NFSU_TEST_DATA(reward_autopilot) {
    // The menu pilot gets through both screens with real keys.
    for (const uint32_t id : {7u, 111u}) {
        Rewards r(game_dir);
        autopilot::MenuPilot pilot;
        pilot.set("Autopilot", 1);
        win(r.career, id);
        r.flow.open_underground_menu();
        int keys = 0;
        for (; keys < 10 && r.flow.screen() == Screen::UgReward; ++keys) {
            const autopilot::MenuStep step = pilot.step(r.flow, r.career);
            if (step.key) r.flow.press(*step.key);
            r.flow.update(300);
        }
        check(keys == 3 && r.career.pending_reward() == 0, "event " + std::to_string(id) + ": three keys to the hub");
    }
}

NFSU_TEST(reward_save_lines) {
    Career c({}, {});
    c.new_game("GOLF", 1, 9500);
    const std::string plain = c.save();
    check(plain.find("junkman") == std::string::npos && plain.find("garagemovie") == std::string::npos,
          "a career without unique parts saves as before");
    Career d({}, {});
    d.take_junkman(3);
    check(d.load(plain) && !d.junkman()[3] && !d.garage_movie_seen() && d.pending_reward() == 0,
          "an older save game loads without them");
    c.take_junkman(0);
    c.take_junkman(8);
    c.take_junkman(kUpgradePaths);  // out of range, ignored
    c.mark_garage_movie_seen();
    check(d.load(c.save()) && d.junkman() == c.junkman() && d.junkman()[8] && d.garage_movie_seen(),
          "saved and loaded");
}
