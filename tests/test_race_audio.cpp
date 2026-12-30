// Fahr- und Menügeräusche und EA Trax: Logik ohne Gerät (Befehle), Ausführung offline auf dem Mischer. Kein Test
// hier öffnet ein Tongerät. Der Mischlauf steht in test_race_mix.cpp.
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../app/hit_sound_input.h"
#include "../app/race_sound_input.h"
#include "assets/chunk.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/music_player.h"
#include "audio/playlist.h"
#include "audio/race_sounds.h"
#include "audio/sfx_player.h"
#include "audio/sound_patch.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/front_end_flow.h"
#include "frontend/screen_sounds.h"
#include "game/career.h"
#include "game/race_simulation.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Alle vier Räder am Boden, Asphalt, ohne Schlupf.
RaceSoundInput rolling(float speed) {
    RaceSoundInput in;
    in.speed = speed;
    for (WheelSound& w : in.wheels) w.grounded = true;
    return in;
}

// Alle Befehle aus n Bildern mit gleichem Eingang.
std::vector<SoundCommand> run(RaceSounds& s, const RaceSoundInput& in, int n) {
    std::vector<SoundCommand> all;
    for (int i = 0; i < n; ++i) {
        const std::vector<SoundCommand> c = s.update(in, kDt);
        all.insert(all.end(), c.begin(), c.end());
    }
    return all;
}

int count(const std::vector<SoundCommand>& c, SoundOp op, Bank bank, int slot = 0) {
    return int(std::count_if(c.begin(), c.end(), [&](const SoundCommand& x) {
        return x.op == op && x.sample.bank == bank && (slot == 0 || x.sample.slot == slot);
    }));
}

// Letzte Lautstärke einer Schleife, -1 ohne Befehl, 0 nach Stop.
float loop_volume(const std::vector<SoundCommand>& c, LoopChannel channel) {
    float v = -1;
    for (const SoundCommand& x : c)
        if (x.op != SoundOp::Shot && x.channel == channel) v = x.op == SoundOp::Stop ? 0.0f : x.volume;
    return v;
}

std::string str(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.3g", v);
    return buf;
}

// Kurze Quelle mit festem Pegel für den Musikspieler.
std::unique_ptr<PcmSource> beep(size_t frames) {
    auto s = std::make_shared<PcmSound>();
    s->rate = 44100;
    s->samples.assign(frames, 500);
    return std::make_unique<SampleSource>(s, false);
}

}  // namespace

NFSU_TEST(audio_playlist) {
    MusicPlaylist p;
    check(p.mode(0) == SongMode::Race && p.mode(18) == SongMode::Race && p.mode(19) == SongMode::Menu &&
              p.mode(25) == SongMode::Menu,
          "EA Trax: Vorgabe 0..18 Rennen, 19..25 Menü (0x4aa88d)");
    check(p.next(MusicContext::Menu) == 19 && p.next(MusicContext::Menu) == 20, "EA Trax: Menü der Reihe nach");
    check(p.next(MusicContext::Race) == 0 && p.next(MusicContext::Race) == 1,
          "EA Trax: Rennen ab der gemerkten Stelle, hinter dem Ende wieder vorn");
    SongList list;
    list.entries[2].mode = SongMode::Off;
    list.entries[3].mode = SongMode::Menu;
    list.entries[5].mode = SongMode::All;
    p.set_list(list);
    check(p.next(MusicContext::Race) == 4, "EA Trax: aus und nur Menü werden im Rennen übersprungen");
    check(p.next(MusicContext::Menu) == 5, "EA Trax: All läuft an beiden Orten");

    MusicPlaylist order;
    SongList moved;
    std::swap(moved.entries[0], moved.entries[3]);
    order.set_list(moved);
    check(order.next(MusicContext::Race) == 3 && order.next(MusicContext::Race) == 1, "EA Trax: eigene Reihenfolge");
    order.previewed(7);
    check(order.next(MusicContext::Race) == 8, "EA Trax: nach dem Probehören geht es dahinter weiter");

    MusicPlaylist silent;
    SongList off;
    for (SongEntry& e : off.entries) e.mode = SongMode::Off;
    silent.set_list(off);
    check(silent.next(MusicContext::Race) == -1, "EA Trax: alles aus, keine Musik");
    off.random = true;
    silent.set_list(off);
    check(silent.next(MusicContext::Menu) == -1, "EA Trax: alles aus, auch zufällig keine Musik");
}

// Every song that is on plays once per round, in both play modes; random mixes the order.
NFSU_TEST(audio_playlist_rounds) {
    for (const bool random : {false, true}) {
        const std::string name = random ? "random" : "sequential";
        SongList list;
        list.random = random;
        list.entries[4].mode = SongMode::Off;
        MusicPlaylist p(12345);
        p.set_list(list);
        std::vector<int> rounds[2];
        for (std::vector<int>& round : rounds)
            for (int k = 0; k < kFirstMenuSong - 1; ++k) round.push_back(p.next(MusicContext::Race));
        for (std::vector<int> round : rounds) {
            const bool in_order = std::is_sorted(round.begin(), round.end());
            check(in_order != random, name + ": order of the round");
            std::sort(round.begin(), round.end());
            check(std::adjacent_find(round.begin(), round.end()) == round.end(), name + ": no song twice in a round");
            check(std::find(round.begin(), round.end(), 4) == round.end() && round.back() < kFirstMenuSong,
                  name + ": only songs that are on in the race");
        }
        check((rounds[0] != rounds[1]) == random, name + ": second round");
    }
}

// What the player sets survives a restart: written to nfsu.ini, read again, and the song is not played.
NFSU_TEST(audio_playlist_saved) {
    Settings before;
    SongList& songs = before.options.songs;
    songs.random = true;
    std::swap(songs.entries[0], songs.entries[1]);
    songs.entries[0].mode = SongMode::Off;   // song 1, a race song
    songs.entries[19].mode = SongMode::Off;  // song 19, the first menu song
    songs.entries[25].mode = SongMode::All;
    const std::string text = format_settings(before);
    Settings after;
    parse_settings(text, after);
    check(after.options.songs == songs && !(after.options.songs == SongList()), "order, switches and play mode return");
    check(format_settings(after, text) == text, "written again it is the same file");

    for (const bool random : {false, true}) {
        after.options.songs.random = random;
        MusicPlaylist p;
        p.set_list(after.options.songs);
        bool heard = false;
        for (int k = 0; k < 200; ++k)
            heard = heard || p.next(MusicContext::Race) == 1 || p.next(MusicContext::Menu) == 19;
        check(!heard, "songs that are off are not played after a restart");
    }

    // A damaged line must not lose a song: the default stays.
    const std::string good = format_songs(SongList());
    const std::string bad[] = {
        "", "1 race", good + ", 1 race", "2" + good.substr(1), "1 loud" + good.substr(6), "27" + good.substr(1)};
    for (const std::string& line : bad) {
        Settings s;
        parse_settings("trax_songs = " + line + "\n", s);
        check(s.options.songs == SongList(), "damaged song list is refused: " + line);
    }
}

NFSU_TEST(audio_music_player) {
    Mixer mixer(44100);
    MusicPlaylist list;
    std::vector<int> started;
    MusicPlayer player(mixer, list, [&](int song) {
        started.push_back(song);
        return beep(2000);
    });
    std::vector<int16_t> out(2 * 1500);
    player.enter(MusicContext::Menu, 1.0f);
    mixer.render(out.data(), 1500);
    player.update();
    player.enter(MusicContext::Menu, 1.0f);
    check(player.song() == 19 && started.size() == 1, "Musik: läuft das Menülied, bleibt es");
    mixer.render(out.data(), 1500);
    player.update();
    check(player.song() == 20, "Musik: nach dem Ende das nächste Menülied");
    player.enter(MusicContext::Race, 1.0f);
    check(player.song() == 0, "Musik: im Rennen die Rennliste");
    player.preview(7);
    check(player.song() == 7, "Musik: Probehören");
    SongList songs;
    songs.entries[9].mode = SongMode::Off;
    list.set_list(songs);
    player.preview(9);
    check(player.song() == -1, "Musik: ein abgeschaltetes Lied bleibt beim Probehören still");
    player.preview(7);
    player.end_preview();
    check(player.song() == 8, "Musik: nach dem Bildschirm geht die Liste weiter");
    player.end_preview();
    check(player.song() == 8 && started.size() == 6, "Musik: ohne Probehören läuft das Lied weiter");
    mixer.set_group_volume(SoundGroup::Music, 0);
    mixer.render(out.data(), 100);
    check(out[150] == 0, "Musik: hängt am Musikregler");
    player.stop();
    player.update();
    check(player.song() == -1 && started.size() == 6, "Musik: nach stop kein Nachrücken");
}

NFSU_TEST(audio_race_events) {
    RaceSoundRules rules;
    rules.wind = nfsu::test::plain_wind();
    RaceSounds s({}, 1, {}, rules);
    RaceSoundInput in = rolling(0);
    in.countdown = 3;
    std::vector<SoundCommand> c = s.update(in, kDt);
    check(count(c, SoundOp::Shot, Bank::Common) == 1, "Start: Countdownton");
    in = rolling(0);
    check(count(run(s, in, 30), SoundOp::Shot, Bank::Common) == 0, "Start: ohne Ereignis kein weiterer Ton");
    in.go = true;
    check(count(s.update(in, kDt), SoundOp::Shot, Bank::Common, 5) == 1, "Start: LOS mit eigenem Ton");

    in = rolling(20);
    in.shifting = true;
    c = run(s, in, 20);
    check(count(c, SoundOp::Shot, Bank::Shift) == 1 && count(c, SoundOp::Shot, Bank::Shift, 2) == 1,
          "Schalten: Auskuppeln einmal");
    in.shifting = false;
    c = run(s, in, 20);
    check(count(c, SoundOp::Shot, Bank::Shift) == 1 && count(c, SoundOp::Shot, Bank::Shift, 1) == 1,
          "Schalten: Einkuppeln einmal");

    in.nitrous = true;
    c = run(s, in, 60);
    check(count(c, SoundOp::Shot, Bank::Nitrous, 3) == 1 && count(c, SoundOp::Start, Bank::Nitrous, 1) == 1,
          "Nitro: Zündton und Schleife");
    in.nitrous = false;
    c = run(s, in, 60);
    check(count(c, SoundOp::Shot, Bank::Nitrous, 2) == 1 && loop_volume(c, LoopChannel::Nitrous) == 0.0f,
          "Nitro: Endton, Schleife aus");

    const float slow = loop_volume(run(s, rolling(25), 60), LoopChannel::Wind1);
    const float fast = loop_volume(run(s, rolling(65), 60), LoopChannel::Wind1);
    check(slow > 0 && fast > slow, "Fahrtwind: wächst mit dem Tempo, " + str(slow) + " < " + str(fast));
    check(loop_volume(run(s, rolling(5), 120), LoopChannel::Wind1) == 0.0f, "Fahrtwind: im Schritttempo aus");

    run(s, rolling(40), 60);
    in = rolling(40);
    in.paused = true;
    in.go = true;
    c = s.update(in, kDt);
    check(count(c, SoundOp::Shot, Bank::Common) == 0 && loop_volume(c, LoopChannel::Wind1) == 0.0f,
          "Pause: Schleifen stumm, keine Einzeltöne");
}

NFSU_TEST(audio_race_collisions) {
    RaceSoundRules rules;
    rules.world_impact = test::plain_impact();
    rules.scrape = test::plain_scrape();
    RaceSounds s({}, 1, {}, rules);
    run(s, rolling(30), 10);
    const auto impacts = [](const std::vector<SoundCommand>& c, int first, int last) {
        return std::count_if(c.begin(), c.end(), [&](const SoundCommand& e) {
            return e.op == SoundOp::Once && e.sample.bank == Bank::Impact && e.sample.slot >= first &&
                   e.sample.slot <= last;
        });
    };
    RaceSoundInput hit = rolling(30);
    WorldHitSound wall;
    wall.direction = {-1, 0, 0};
    wall.impulse = 20;
    wall.sliding = 30;
    hit.world_hits = {wall};
    std::vector<SoundCommand> c = s.update(hit, kDt);
    check(impacts(c, 39, 41) == 1 && count(c, SoundOp::Start, Bank::Scrape) == 1, "wall: a hit and the scraping");
    c = run(s, hit, 60);
    check(impacts(c, 1, 42) == 0 && loop_volume(c, LoopChannel::Scrape1) > 0.2f,
          "wall: along it only the scraping, no new hits");
    check(loop_volume(run(s, rolling(30), 60), LoopChannel::Scrape1) == 0.0f, "wall: silent away from it");

    RaceSoundInput rub = rolling(30);
    WorldHitSound car;
    car.other = 1;
    car.impulse = 2;
    car.part = HitPart::Side;
    rub.world_hits = {car};
    check(impacts(s.update(rub, kDt), 35, 38) == 1, "car: another one at the side");

    hit.paused = true;
    c = s.update(hit, kDt);
    check(impacts(c, 1, 42) == 0 && loop_volume(c, LoopChannel::WorldHit1) == 0.0f, "pause: silent");
}

NFSU_TEST(audio_menu_sounds) {
    // Probe k des Menüs (0x4ccd20) liegt auf Platz k + 1.
    check(menu_sample(MenuSound::Up).slot == 1 && menu_sample(MenuSound::Down).slot == 2 &&
              menu_sample(MenuSound::Left).slot == 3 && menu_sample(MenuSound::Right).slot == 4 &&
              menu_sample(MenuSound::Select).slot == 5 && menu_sample(MenuSound::Back).slot == 6 &&
              menu_sample(MenuSound::Dialog).slot == 11,
          "Menü: Plätze in FE_COMMON");
}

NFSU_TEST_DATA(audio_menu_events) {
    frontend::FrontEndFlow flow = frontend::FrontEndFlow::load(game_dir);
    using frontend::MenuKey;
    using frontend::UiSound;
    flow.press(MenuKey::Back);  // without a profile: asks about quitting
    flow.press(MenuKey::Back);  // and closes the question
    check(flow.take_ui_sounds() == std::vector<UiSound>{UiSound::Back, UiSound::Dialog, UiSound::Back},
          "Menü: Zurück im Hauptmenü fragt");
    flow.press(MenuKey::Down);
    flow.press(MenuKey::Up);
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Back);
    const std::vector<UiSound> got = flow.take_ui_sounds();
    check(got == std::vector<UiSound>{UiSound::Down, UiSound::Up, UiSound::Select, UiSound::Back},
          "Menü: runter, hoch, Auswahl, zurück (" + std::to_string(got.size()) + " Töne)");
    check(flow.take_ui_sounds().empty(), "Menü: jeder Ton nur einmal");
}

// Which screen changes the sounds of the keys (0x4cd0d0).
NFSU_TEST(audio_menu_sounds_by_screen) {
    using frontend::screen_sound;
    using S = MenuSound;
    const auto row = [](const char* package) {
        std::vector<std::optional<S>> sounds;
        for (const S key : {S::Up, S::Down, S::Left, S::Right, S::Select, S::Back})
            sounds.push_back(screen_sound(key, package));
        return sounds;
    };
    using Row = std::vector<std::optional<S>>;
    const Row plain = {S::Up, S::Down, S::Left, S::Right, S::Select, S::Back};
    const Row garage = {std::nullopt, std::nullopt, S::GarageLeft, S::GarageRight, S::Select, S::Back};
    for (const char* p :
         {"MU_Garage.fng", "MU_GarageDecals_Zone.fng", "MU_QuickRaceCarSelect.fng", "MU_MainMenuCarCustomize.fng"})
        check(row(p) == garage, std::string(p) + " sounds like the garage");
    for (const char* p : {"MU_Main_PC.fng", "MU_UG_MapScreen.fng", "MU_GaragePresets.fng", "PC_ColorPicker.fng"})
        check(row(p) == plain, std::string(p) + " sounds like the main menu");
    check(row("MU_UG_ChooseCareerCar.fng") ==
              Row{std::nullopt, std::nullopt, S::CareerCarLeft, S::CareerCarRight, S::Choose, S::Back},
          "the first career car has sounds of its own");
    check(row("EA_TRAX_Jukebox.fng") == Row{S::Up, S::Down, std::nullopt, std::nullopt, S::TraxSelect, S::Back},
          "EA Trax");
    check(frontend::performance_sound(0) == S::Weight && frontend::performance_sound(8) == S::Brakes,
          "performance parts in the order of their paths");
}

// Every menu sound has its sample, and the program of FE_MB takes the same place for the id as menu_sample.
NFSU_TEST_DATA(audio_menu_banks) {
    const BankPaths paths = menu_sound_paths(game_dir);
    const std::string& front_end = paths[size_t(Bank::FrontEnd)];
    const SoundBank common = SoundBank::load(paths[size_t(Bank::Common)]);
    const SoundBank own = SoundBank::load(front_end);
    for (size_t i = 0; i < kMenuSounds; ++i) {
        const SampleRef ref = menu_sample(static_cast<MenuSound>(i));
        check((ref.bank == Bank::FrontEnd ? own : common).find_slot(ref.slot) != nullptr,
              "menu sound " + std::to_string(i) + " has a sample");
    }
    const auto program = SoundPatch::load(front_end, "PlayFrontEndSample");
    const auto place = [&](int id) {
        PatchState state(program);
        state.set(ImpactParam::Volume, id - 0x12);  // the first parameter of this class is the sample
        state.tick(kPatchTickMs);
        for (const PatchVoice& v : state.voices())
            if (v.on) return v.slot;
        return 0;
    };
    const std::pair<int, MenuSound> ids[] = {{0x28, MenuSound::Choose},     {0x31, MenuSound::GarageRight},
                                             {0x3b, MenuSound::PaintGroup}, {0x3e, MenuSound::Vinyls},
                                             {0x47, MenuSound::Brakes},     {0x49, MenuSound::Chassis}};
    for (const auto& [id, sound] : ids)
        check(place(id) == menu_sample(sound).slot, "place of the id " + std::to_string(id));
    check(place(0x4c) == 0, "Left and Right are silent on EA Trax");
}

NFSU_TEST_DATA(audio_garage_events) {
    using frontend::MenuKey;
    using frontend::Screen;
    using S = MenuSound;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    career.new_game("GOLF", 1, 9500);
    frontend::FrontEndFlow flow = frontend::FrontEndFlow::load(game_dir);
    flow.set_career(&career);
    flow.open_career_garage();
    flow.take_ui_sounds();
    const auto sounds = [&](std::initializer_list<MenuKey> keys) {
        for (const MenuKey k : keys) flow.press(k);
        return flow.take_ui_sounds();
    };
    using List = std::vector<S>;
    check(sounds({MenuKey::Down, MenuKey::Up}).empty(), "garage: up and down are silent");
    check(sounds({MenuKey::Right, MenuKey::Left}) == List{S::GarageRight, S::GarageLeft}, "garage: left and right");
    check(sounds({MenuKey::Accept}) == List{S::Select}, "garage: visual parts");
    check(sounds({MenuKey::Accept, MenuKey::Back}) == List{S::Body, S::Back}, "visual parts: body");
    check(sounds({MenuKey::Right, MenuKey::Accept, MenuKey::Back}) == List{S::GarageRight, S::Rims, S::Back},
          "visual parts: rims");
    sounds({MenuKey::Back, MenuKey::Right, MenuKey::Accept});
    check(flow.screen() == Screen::UgShop, "the performance parts are open");
    check(sounds({MenuKey::Down}) == List{S::GarageRight}, "performance parts: next row");
    const List opened = sounds({MenuKey::Accept});
    check(!opened.empty() && opened.front() == S::Transmission, "performance parts: the sound of the part");
}

// Jede Bank jeder Ausstattung ist da und hat alle Plätze, die die Logik verlangt.
NFSU_TEST_DATA(audio_race_banks) {
    Mixer mixer(44100);
    int missing = 0, asked = 0;
    std::vector<SampleRef> wanted = race_samples();
    wanted.push_back(menu_sample(MenuSound::Dialog));  // höchster Menüplatz
    for (int car = 0; car < 20; car += 4) {
        for (int level = 0; level < 4; ++level) {
            for (const bool drift : {false, true}) {
                SfxPlayer sfx(mixer,
                              race_sound_paths(game_dir, {car, level, level, level, drift, level, kFirstTurboBrand}));
                for (const SampleRef ref : wanted) {
                    ++asked;
                    if (!sfx.sample(ref)) ++missing;
                }
            }
        }
    }
    check(missing == 0, "Bänke: " + std::to_string(missing) + " von " + std::to_string(asked) + " Proben fehlen");
}

// Dieselbe Brücke wie im Spiel an einem Rennen ohne Fenster: Countdown, LOS, Schalten, Fahrtwind; die Reifen
// quietschen nicht dauernd.
NFSU_TEST_DATA(audio_race_drive) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.autodrive = true;
    setup.opponent_cars = {"SKYLINE", "SUPRA"};
    RaceSimulation sim(game_dir, setup);
    const std::vector<CarTypeInfo> types = load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    RaceSounds sounds(app::player_sound_car(sim, types), 1, {}, load_race_sound_rules(race_sound_paths(game_dir, {})));
    const std::vector<bool> large = app::large_traffic(sim, types);
    CameraView camera;
    EngineFrame engines;
    RaceSoundInput in;
    std::vector<SoundCommand> all;
    int frames = 0, skidding = 0;
    constexpr float kFaint = 0.05f;
    for (; frames < 45 * 60; ++frames) {
        sim.update(kDt);
        for (const RaceEvent& e : sim.take_events()) app::add_sound_event(in, e);
        app::fill_sound_input(in, sim);
        app::fill_world_hits(in, sim, sim.take_body_contacts());
        const Vehicle& car = *sim.racer(0).vehicle;
        camera.target = car.position();
        camera.eye = car.position() - car.forward() * 6 + Vec3{0, 0, 2};
        app::fill_engine_frame(engines, sim, camera, EngineView::Outside);
        app::fill_sound_scene(in, sim, engines, large);
        bool heard = false;
        for (const SoundCommand& c : sounds.update(in, kDt)) {
            if (c.sample.bank == Bank::Skid) heard = heard || (c.op != SoundOp::Stop && c.volume > kFaint);
            if (c.op != SoundOp::Set) all.push_back(c);
        }
        skidding += heard;
        in = {};
    }
    const int digits = count(all, SoundOp::Shot, Bank::Common, 1), go = count(all, SoundOp::Shot, Bank::Common, 5);
    const int shifts = count(all, SoundOp::Shot, Bank::Shift);
    const int impacts = count(all, SoundOp::Once, Bank::Impact);
    check(digits == 3 && go == 1,
          "Rennen: " + std::to_string(digits) + " Countdowntöne, " + std::to_string(go) + " LOS");
    check(shifts >= 2 && shifts < 60, "Rennen: " + std::to_string(shifts) + " Schalttöne in 45 s");
    check(count(all, SoundOp::Start, Bank::Wind) >= 1, "Rennen: Fahrtwind");
    check(count(all, SoundOp::Start, Bank::Road) >= 2, "Rennen: Straßengeräusch");
    check(skidding < frames / 2, "Rennen: Reifen " + str(double(skidding) / 60) + " s von 45 s");
    check(impacts < 40, "Rennen: " + std::to_string(impacts) + " Stöße");
}
