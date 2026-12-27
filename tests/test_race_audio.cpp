// Fahr- und Menügeräusche und EA Trax: Logik ohne Gerät (Befehle), Ausführung offline auf dem Mischer. Kein Test
// hier öffnet ein Tongerät. Der Mischlauf schreibt .local/audio/race_sounds.wav (nicht einchecken).
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../app/race_sound_input.h"
#include "audio/engine_sound.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/music_player.h"
#include "audio/playlist.h"
#include "audio/race_sounds.h"
#include "audio/sfx_player.h"
#include "audio/wav.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/front_end_flow.h"
#include "game/race_simulation.h"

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

double rms(const std::vector<int16_t>& s, double from, double to) {
    const size_t a = size_t(from * 44100) * 2, b = (std::min)(size_t(to * 44100) * 2, s.size());
    double sum = 0;
    for (size_t i = a; i < b; ++i) sum += double(s[i]) * s[i];
    return std::sqrt(sum / double(b - a));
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

NFSU_TEST(audio_race_tyres) {
    RaceSounds s;
    std::vector<SoundCommand> c = run(s, rolling(30), 60);
    check(count(c, SoundOp::Start, Bank::Skid) == 0, "Reifen: ohne Schlupf still");

    RaceSoundInput spin = rolling(10);
    spin.wheels[2].slip_long = 3.0f;
    c = run(s, spin, 5);
    check(count(c, SoundOp::Start, Bank::Skid) == 0, "Reifen: Anlaufzeit 0,15 s");
    c = run(s, spin, 30);
    const float light = loop_volume(c, LoopChannel::SkidSpin);
    check(count(c, SoundOp::Start, Bank::Skid, 2) == 1 && light > 0.05f,
          "Reifen: Durchdrehen quietscht, " + str(light));
    spin.wheels[2].slip_long = -8.0f;  // blockiert
    const float hard = loop_volume(run(s, spin, 30), LoopChannel::SkidSpin);
    check(hard > light, "Reifen: mehr Schlupf ist lauter, " + str(hard));
    check(loop_volume(run(s, rolling(10), 60), LoopChannel::SkidSpin) == 0.0f, "Reifen: ohne Schlupf wieder aus");

    RaceSoundInput side = rolling(30);
    side.wheels[0].slip_side = 6.0f;
    c = run(s, side, 30);
    check(count(c, SoundOp::Start, Bank::Skid, 1) == 1 && count(c, SoundOp::Start, Bank::Skid, 2) == 0,
          "Reifen: Querschlupf auf eigenem Kanal");

    RaceSounds dirt;
    side.wheels[0].surface = 8;
    check(count(run(dirt, side, 30), SoundOp::Start, Bank::Skid) == 0, "Reifen: auf Feldweg (Belag 8) kein Quietschen");
    RaceSounds air;
    side.wheels[0].surface = 0;
    side.wheels[0].grounded = false;
    check(count(run(air, side, 30), SoundOp::Start, Bank::Skid) == 0, "Reifen: in der Luft still");
}

NFSU_TEST(audio_race_events) {
    RaceSounds s;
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

    const float slow = loop_volume(run(s, rolling(25), 60), LoopChannel::Wind);
    const float fast = loop_volume(run(s, rolling(65), 60), LoopChannel::Wind);
    check(slow > 0 && fast > slow, "Fahrtwind: wächst mit dem Tempo, " + str(slow) + " < " + str(fast));
    check(loop_volume(run(s, rolling(5), 120), LoopChannel::Wind) == 0.0f, "Fahrtwind: im Schritttempo aus");

    run(s, rolling(40), 60);
    in = rolling(40);
    in.paused = true;
    in.go = true;
    c = s.update(in, kDt);
    check(count(c, SoundOp::Shot, Bank::Common) == 0 && loop_volume(c, LoopChannel::Wind) == 0.0f,
          "Pause: Schleifen stumm, keine Einzeltöne");
}

NFSU_TEST(audio_race_collisions) {
    RaceSounds s;
    run(s, rolling(30), 10);
    RaceSoundInput hit = rolling(30);
    hit.wall_contact = true;
    hit.wall_impact = 20;
    std::vector<SoundCommand> c = s.update(hit, kDt);
    check(count(c, SoundOp::Shot, Bank::Impact, 3) == 1 && count(c, SoundOp::Start, Bank::Scrape) == 1,
          "Wand: harter Stoß und Schleifen");
    check(count(run(s, hit, 10), SoundOp::Shot, Bank::Impact) == 0, "Wand: kein Dauerfeuer");

    RaceSoundInput grind = rolling(30);
    grind.wall_contact = true;
    grind.wall_impact = 3;
    c = run(s, grind, 60);
    check(count(c, SoundOp::Shot, Bank::Impact) == 0 && loop_volume(c, LoopChannel::Scrape) > 0.2f,
          "Wand: Entlangschleifen ohne neue Stöße");
    check(loop_volume(run(s, rolling(30), 60), LoopChannel::Scrape) == 0.0f, "Wand: weg von der Wand ist Ruhe");

    RaceSoundInput light = rolling(30);
    light.car_impact = 3;
    check(count(s.update(light, kDt), SoundOp::Shot, Bank::Impact, 4) == 1, "Auto: leichter Stoß");
    run(s, rolling(30), 30);
    light.car_impact = 1;
    check(count(s.update(light, kDt), SoundOp::Shot, Bank::Impact) == 0, "Auto: Berührung unter der Schwelle still");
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

// Jede Bank jeder Ausstattung ist da und hat alle Plätze, die die Logik verlangt.
NFSU_TEST_DATA(audio_race_banks) {
    Mixer mixer(44100);
    int missing = 0, asked = 0;
    std::vector<SampleRef> wanted = race_samples();
    wanted.push_back(menu_sample(MenuSound::Dialog));  // höchster Menüplatz
    for (int car = 0; car < 20; car += 4) {
        for (int level = 0; level < 4; ++level) {
            for (const bool drift : {false, true}) {
                SfxPlayer sfx(mixer, race_sound_paths(game_dir, {car, level, level, level, drift}));
                for (const SampleRef ref : wanted) {
                    ++asked;
                    if (!sfx.sample(ref)) ++missing;
                }
            }
        }
    }
    check(missing == 0, "Bänke: " + std::to_string(missing) + " von " + std::to_string(asked) + " Proben fehlen");
}

// 12 s nach Drehbuch durch Logik, Bänke und Mischer: Pegel je Abschnitt, Dauer, Übersteuerung.
NFSU_TEST_DATA(audio_race_mix) {
    Mixer mixer(44100);
    for (int g = 0; g < kSoundGroups; ++g)  // Regler wie im Spiel
        mixer.set_group_volume(static_cast<SoundGroup>(g), kDefaultGroupVolume);
    std::vector<int16_t> pcm;
    {
        SfxPlayer sfx(mixer, race_sound_paths(game_dir, {1, 0, 1, 0, false}));
        RaceSounds sounds;
        EngineCar car;
        car.info.engine_volume = 24500;
        car.info.exhaust_volume = 32767;
        EngineSounds engines(mixer, game_dir, {car});
        EngineFrame engine;
        engine.cars.resize(1);
        engine.cars[0].drive.gear = 2;
        engine.ear = {-6, 0, 2};
        constexpr int kStep = 735;  // 1/60 s bei 44100 Hz
        for (int frame = 0; frame < 12 * 60; ++frame) {
            const float t = float(frame) * kDt;
            RaceSoundInput in = rolling(t < 3 ? 0.0f : (std::min)(70.0f, (t - 3) * 14));
            if (frame == 60) in.countdown = 3;
            if (frame == 114) in.countdown = 2;
            if (frame == 168) in.countdown = 1;
            if (frame == 180) in.go = true;
            if (t >= 3 && t < 4) in.wheels[2].slip_long = in.wheels[3].slip_long = 7;
            in.shifting = t >= 5 && t < 5.2f;
            in.nitrous = t >= 6 && t < 7.5f;
            if (t >= 8 && t < 9) in.wheels[0].slip_side = 7;
            if (frame == 570) in.wall_impact = 18, in.wall_contact = true;
            if (t > 9.5f && t < 10.5f) in.wall_contact = true;
            if (frame == 660) in.car_impact = 9;
            EngineDrive& drive = engine.cars[0].drive;
            drive.throttle = t < 3 ? 0.0f : 1.0f;
            drive.torque = drive.throttle * 100;
            drive.rpm = t < 3 ? 1000 : 1000 + 9000 * std::fmod(t, 2.0f) / 2.0f;
            sfx.execute(sounds.update(in, kDt));
            engines.update(engine, kDt);
            pcm.resize(pcm.size() + 2 * kStep);
            mixer.render(pcm.data() + pcm.size() - 2 * kStep, kStep);
        }
    }
    // Schleifen enden mit dem Spieler, Einzeltöne klingen aus: danach Stille.
    const size_t played = pcm.size() / 2;
    pcm.resize((played + 5 * 44100) * 2);
    mixer.render(pcm.data() + played * 2, 5 * 44100);
    check(played == 12 * 44100, "Mischlauf: 12 s, " + str(double(played) / 44100));
    check(mixer.voice_count() == 0 && rms(pcm, 16, 17) == 0, "Mischlauf: nach dem Ende still");
    const double idle = rms(pcm, 0.2, 0.9), start = rms(pcm, 3.2, 4), fast = rms(pcm, 7.6, 8);
    check(idle > 100 && start > idle * 1.3 && fast > idle * 1.3,
          "Mischlauf: Leerlauf " + str(idle) + ", Anfahren " + str(start) + ", schnell " + str(fast));
    check(rms(pcm, 9.5, 9.8) > rms(pcm, 9.2, 9.5), "Mischlauf: der Wandstoß hebt den Pegel");
    check(mixer.clipped() < pcm.size() / 500, "Mischlauf: " + str(double(mixer.clipped())) + " Werte begrenzt");
    const std::string dir = path_join(exe_directory(), "../audio");
    make_directory(dir);
    write_wav(path_join(dir, "race_sounds.wav"), 44100, 2, pcm.data(), played);
}

// Dieselbe Brücke wie im Spiel an einem Rennen ohne Fenster: Countdown, LOS, Schalten, Fahrtwind; die Reifen
// quietschen nicht dauernd.
NFSU_TEST_DATA(audio_race_drive) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.autodrive = true;
    setup.opponent_cars = {"SKYLINE", "SUPRA"};
    RaceSimulation sim(game_dir, setup);
    RaceSounds sounds;
    RaceSoundInput in;
    std::vector<SoundCommand> all;
    int frames = 0, skidding = 0;
    bool side = false, spin = false;
    for (; frames < 45 * 60; ++frames) {
        sim.update(kDt);
        for (const RaceEvent& e : sim.take_events()) app::add_sound_event(in, e);
        app::fill_sound_input(in, sim, sim.take_player_impact());
        for (const SoundCommand& c : sounds.update(in, kDt)) {
            if (c.op != SoundOp::Shot && c.channel == LoopChannel::SkidSide) side = c.op != SoundOp::Stop;
            if (c.op != SoundOp::Shot && c.channel == LoopChannel::SkidSpin) spin = c.op != SoundOp::Stop;
            if (c.op != SoundOp::Set) all.push_back(c);
        }
        skidding += side || spin;
        in = {};
    }
    const int digits = count(all, SoundOp::Shot, Bank::Common, 1), go = count(all, SoundOp::Shot, Bank::Common, 5);
    const int shifts = count(all, SoundOp::Shot, Bank::Shift);
    const int impacts = count(all, SoundOp::Shot, Bank::Impact);
    check(digits == 3 && go == 1,
          "Rennen: " + std::to_string(digits) + " Countdowntöne, " + std::to_string(go) + " LOS");
    check(shifts >= 2 && shifts < 60, "Rennen: " + std::to_string(shifts) + " Schalttöne in 45 s");
    check(count(all, SoundOp::Start, Bank::Wind) >= 1, "Rennen: Fahrtwind");
    check(skidding < frames / 2, "Rennen: Reifen " + str(double(skidding) / 60) + " s von 45 s");
    check(impacts < 40, "Rennen: " + std::to_string(impacts) + " Stöße");
}
