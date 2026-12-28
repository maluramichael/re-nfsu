// Engine sound (engine/audio/sound_patch.h, engine_sound.h): the mixing curves of the banks, the gear shifts, the
// distance of the opponents and a run-up through the gears, mixed without a device.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "../app/race_sound_input.h"
#include "audio/engine_sound.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/race_mix.h"
#include "audio/sound_patch.h"
#include "audio/wav.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "scene/car_model.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

std::string str(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.5g", v);
    return buf;
}

// Made-up record with easy numbers.
EngineSoundInfo record() {
    EngineSoundInfo s;
    s.engine_volume = 20000;
    s.exhaust_volume = 30000;
    s.up_drop = 1000;
    s.up_drop_ms = 200;
    s.up_over = 1500;
    s.up_over_ms = 300;
    s.up_push_ms = 400;
    s.up_push = 0.2f;
    s.down_drop = 800;
    s.down_drop_ms = 200;
    s.down_blip = 900;
    s.down_blip_ms = 300;
    s.down_fall = 500;
    s.down_fall_ms = 300;
    s.down_join = 0.5f;
    s.view_angle = 200;
    s.hood_view_angle = 1000;
    s.surge_seconds = 8;
    s.surge_volume = 8000;
    s.surge_engine = 1;
    s.surge_fall_ms = 3000;
    return s;
}

struct Extremes {
    float low = 1e9f, high = -1e9f, load_low = 1e9f, load_high = -1e9f;
    int loudest = 0;
};

Extremes drive(EngineSound& s, const EngineDrive& in, double seconds) {
    Extremes e;
    const int frames = int(std::ceil(seconds * 60 - 0.001));
    for (int i = 0; i < frames; ++i) {
        s.update(in, 200, kDt);
        e.low = (std::min)(e.low, s.tone().rpm);
        e.high = (std::max)(e.high, s.tone().rpm);
        e.load_low = (std::min)(e.load_low, s.tone().load);
        e.load_high = (std::max)(e.load_high, s.tone().load);
        e.loudest = (std::max)(e.loudest, s.tone().exhaust_volume);
    }
    return e;
}

EngineDrive in_gear(int gear, float rpm, float throttle) {
    EngineDrive d;
    d.gear = gear;
    d.rpm = rpm;
    d.throttle = throttle;
    d.torque = throttle * 90;
    return d;
}

// Voices of a bank with full volume after the fade-in.
std::vector<PatchVoice> settled(const std::shared_ptr<const SoundPatch>& patch, int rpm, int load, int pitch = 0) {
    PatchState s(patch);
    s.set(PatchParam::EngineRpm, rpm);
    s.set(PatchParam::ExhaustRpm, rpm);
    s.set(PatchParam::EngineLoad, load);
    s.set(PatchParam::ExhaustLoad, load);
    s.set(PatchParam::EngineVolume, 0x7fff);
    s.set(PatchParam::ExhaustVolume, 0x7fff);
    s.set(PatchParam::Pitch, pitch);
    for (int i = 0; i < 40; ++i) s.tick(10);
    return s.voices();
}

// Volume of the two coasting voices (places 1 and 2) and of the two under load (3 and 4).
struct PairVolumes {
    int coast = 0;
    int load = 0;
};

PairVolumes pair_volumes(const std::vector<PatchVoice>& voices) {
    PairVolumes sum;
    for (const PatchVoice& v : voices) (v.slot <= 2 ? sum.coast : sum.load) += v.volume;
    return sum;
}

// Every place once; a voice without volume is switched off.
bool four_voices(const std::vector<PatchVoice>& voices) {
    int places = 0;
    for (const PatchVoice& v : voices) {
        if (v.slot < 1 || v.slot > 4 || v.on != (v.volume > 0)) return false;
        places |= 1 << v.slot;
    }
    return voices.size() == 4 && places == 0x1e;
}

int highest_pitch(const std::vector<PatchVoice>& voices) {
    int pitch = 0;
    for (const PatchVoice& v : voices) pitch = (std::max)(pitch, v.pitch);
    return pitch;
}

// One bank over the whole range of engine speeds, without load and under full load.
void check_bank(const std::string& path) {
    const std::string name = path.substr(path.size() - std::string("C0U0_M0_ENG_MB.abk").size());
    const auto patch = SoundPatch::load(path);
    bool four = true, rises = true, octave = true, coasting = true, pulling = true;
    int last = 0;
    for (int rpm = 0; rpm <= 1024 && four; rpm += 16) {
        const std::vector<PatchVoice> off = settled(patch, rpm, 0), on = settled(patch, rpm, 1024);
        four = four_voices(off) && four_voices(on);
        const int pitch = highest_pitch(off);
        rises = rises && pitch + 2 >= last && pitch == highest_pitch(on);
        last = pitch;
        for (const PatchVoice& v : off) octave = octave && std::abs(v.pitch * (v.slot % 2 == 0 ? 2 : 1) - pitch) <= 2;
        const PairVolumes idle = pair_volumes(off), full = pair_volumes(on);
        coasting = coasting && idle.coast > idle.load;
        pulling = pulling && full.load > full.coast && full.load > 1000;
    }
    check(four, name + ": places 1 to 4, silent voices are off");
    check(rises && last > kPatchPitchUnit, name + ": pitch rises with the engine speed");
    check(octave, name + ": the voices for high revs play an octave lower");
    check(coasting && pulling, name + ": coasting voices without load, load voices with it");
}

double rms(const std::vector<int16_t>& s, size_t from, size_t to) {
    double sum = 0;
    for (size_t i = from; i < to; ++i) sum += double(s[i]) * s[i];
    return std::sqrt(sum / double((std::max)(size_t(1), to - from)));
}

}  // namespace

NFSU_TEST(audio_engine_shift) {
    EngineSound s(record(), false);
    Extremes e = drive(s, in_gear(2, 8000, 1), 1);
    check(e.low == 8000 && e.high == 8000 && s.tone().load == 100, "engine: without a shift the speed of the car");

    e = drive(s, in_gear(3, 6000, 1), 2);
    check(std::fabs(e.low - 6000) < 1 && e.high <= 8000, "upshift: ends at the real speed, " + str(e.low));
    check(e.load_low == 0 && s.tone().load == 100, "upshift: the load is cut and comes back");

    EngineSound up(record(), false);
    drive(up, in_gear(2, 8000, 1), 1);
    drive(up, in_gear(3, 6000, 1), 0.2);
    check(up.tone().rpm > 6900 && up.tone().rpm < 7200, "upshift: first falls by the drop, " + str(up.tone().rpm));
    e = drive(up, in_gear(3, 6000, 1), 0.1);
    check(e.high > 7200 && e.high <= 7500, "upshift: then starts above the real speed, " + str(e.high));

    e = drive(s, in_gear(2, 7000, 0), 3);
    check(e.low < 5400 && e.high > 7700, "downshift: drop and blip, " + str(e.low) + " to " + str(e.high));
    check(e.load_high > 90 && s.tone().load == 0 && s.tone().rpm == 7000, "downshift: load on the blip, then coasting");

    EngineSound slow(record(), false);
    drive(slow, in_gear(2, 2500, 1), 1);
    e = drive(slow, in_gear(3, 2000, 1), 1);
    check(e.high == 2000, "upshift: below 3000 nothing is played");
    e = drive(slow, in_gear(1, 2000, 0), 1);
    check(e.low == 2000 && e.high == 2000, "into neutral: nothing is played");

    EngineSound other(record(), true);
    drive(other, in_gear(2, 2500, 1), 1);
    e = drive(other, in_gear(3, 2000, 1), 0.25);
    check(e.low == 2500 && e.high == 2500, "opponent: the speed is held for the start of the shift");

    // One long frame gives the same as many short ones.
    EngineSound a(record(), false), b(record(), false);
    for (int i = 0; i < 90; ++i) a.update(in_gear(2 + i / 60, 7000, 1), 200, kDt);
    for (int i = 0; i < 45; ++i) b.update(in_gear(2 + i / 30, 7000, 1), 200, 2 * kDt);
    check(std::fabs(a.tone().rpm - b.tone().rpm) < 1 && a.tone().engine_volume == b.tone().engine_volume,
          "engine: the same at 60 and 30 frames per second");
}

NFSU_TEST(audio_engine_volume) {
    EngineSound behind(record(), false), front(record(), false);
    for (int i = 0; i < 10; ++i) {
        behind.update(in_gear(2, 2000, 0), 0, kDt);
        front.update(in_gear(2, 2000, 0), 1024, kDt);
    }
    check(behind.tone().exhaust_volume > 29000 && behind.tone().engine_volume < 1000, "volume: behind the exhaust");
    check(front.tone().engine_volume > 19000 && front.tone().exhaust_volume < 1000, "volume: in front the engine");

    EngineSound s(record(), false);
    EngineDrive in = in_gear(3, 9000, 1);
    in.ratio = 2;
    drive(s, in, 1);
    const int early = s.tone().exhaust_volume;
    drive(s, in, 5);
    check(s.surge() == 1 && s.tone().exhaust_volume > early, "volume: grows at high speed under load");
    drive(s, in_gear(3, 3000, 0), 4);
    check(s.surge() == 0 && s.tone().exhaust_volume < early, "volume: and falls again");
}

NFSU_TEST(audio_engine_distance) {
    check(engine_distance_volume(1, 0) == 1 && engine_distance_volume(150, 0) < 0.001f, "distance: 2 to 150 m ahead");
    float last = 2;
    bool falls = true;
    for (int d = 2; d <= 150; ++d) {
        falls = falls && engine_distance_volume(float(d), 0) <= last;
        last = engine_distance_volume(float(d), 0);
    }
    check(falls, "distance: farther is never louder");
    const float ahead = engine_distance_volume(50, 0), side = engine_distance_volume(50, 1.5708f),
                back = engine_distance_volume(50, 3.1416f);
    check(ahead > side && side > back && back > 0, "distance: a car behind is quieter than one ahead");
    check(std::fabs(engine_distance_volume(50, -1.5708f) - side) < 0.001f, "distance: left like right");
    check(engine_doppler(0) == 1 && engine_doppler(30) < 1 && engine_doppler(-30) > 1, "Doppler: away is lower");

    const auto car = [](int family, int level) { return EngineCar{family, level, {}}; };
    const std::vector<EngineBankChoice> c =
        choose_engine_banks({car(0, 1), car(2, 3), car(0, 3), car(1, 0), car(3, 0)});
    check(c.size() == 5 && c[0].family == 0 && c[0].level == 1, "banks: the player has the own one");
    check(c[1].family == 2 && c[1].level == 3 && c[2].family == 0 && c[2].level == 1, "banks: two engines at most");
    check(c[3].family != c[4].family, "banks: other engines take turns with the two");
    check(choose_engine_banks({}).empty(), "banks: no cars, no banks");
}

// All 32 engine and exhaust banks: four voices, pitch and volume over engine speed and load.
NFSU_TEST_DATA(audio_engine_patch_curves) {
    for (int bank = 0; bank < 16; ++bank) {
        check_bank(engine_bank_path(game_dir, bank / 4, bank % 4));
        check_bank(exhaust_bank_path(game_dir, bank / 4, bank % 4));
    }
}

NFSU_TEST_DATA(audio_engine_patch_values) {
    // Curve ends read from the file with a separate script.
    const auto patch = SoundPatch::load(engine_bank_path(game_dir, 0, 0));
    const auto highest = [&](int rpm, int pitch) { return highest_pitch(settled(patch, rpm, 1024, pitch)); };
    check(std::abs(highest(0, 0) - 691) <= 1 && std::abs(highest(1024, 0) - 20994) <= 2,
          "C0U0: pitch " + str(highest(0, 0)) + " to " + str(highest(1024, 0)));
    check(std::abs(highest(1024, -8192) - 10497) <= 2, "C0U0: pitch parameter at half");
    PatchState fade(patch);
    fade.set(PatchParam::EngineRpm, 500);
    fade.set(PatchParam::EngineLoad, 1024);
    fade.set(PatchParam::EngineVolume, 0x7fff);
    const auto sum = [&] {
        int v = 0;
        for (const PatchVoice& x : fade.voices()) v += x.volume;
        return v;
    };
    for (int i = 0; i < 3; ++i) fade.tick(10);
    const int early = sum();
    for (int i = 0; i < 40; ++i) fade.tick(10);
    check(early < sum() / 2, "C0U0: starts with a fade, " + str(early) + " of " + str(sum()));
}

// Damaged files are refused, never followed.
NFSU_TEST_DATA(audio_engine_patch_damaged) {
    const std::vector<uint8_t> good = read_file(engine_bank_path(game_dir, 0, 0));
    int refused = 0, tried = 0;
    for (size_t size = 0; size < 0x2000 && size < good.size(); size += 97) {
        ++tried;
        try {
            SoundPatch::parse(std::vector<uint8_t>(good.begin(), good.begin() + std::ptrdiff_t(size)), "cut");
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    check(refused > 0, "cut files: " + std::to_string(refused) + " of " + std::to_string(tried) + " refused");
}

// One car from the start through its gears, as the game plays it. Writes .local/audio/engine_run_up.wav.
NFSU_TEST_DATA(audio_engine_run_up) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    const CarCatalog catalog(game_dir);
    Mixer mixer(44100);
    mixer.set_group_volume(SoundGroup::Engine, kDefaultGroupVolume);
    RaceMix().apply(mixer);
    std::vector<int16_t> pcm;
    std::vector<float> rpm;
    int top_gear = 0;
    {
        EngineSounds engines(mixer, game_dir, app::engine_cars(sim, catalog.cars()));
        EngineFrame frame;
        constexpr size_t kStep = 735;
        for (int i = 0; i < 24 * 60; ++i) {
            sim.update(kDt);
            sim.take_events();
            CameraView camera;
            const Vehicle& v = *sim.racer(0).vehicle;
            camera.target = v.position();
            camera.eye = v.position() - v.forward() * 6 + Vec3{0, 0, 2};
            app::fill_engine_frame(frame, sim, camera, EngineView::Outside);
            engines.update(frame, kDt);
            rpm.push_back(engines.car(0).tone().rpm);
            top_gear = (std::max)(top_gear, v.gear());
            pcm.resize(pcm.size() + 2 * kStep);
            mixer.render(pcm.data() + pcm.size() - 2 * kStep, kStep);
        }
        check(mixer.voice_count() >= 2 && mixer.voice_count() <= 8, "run-up: at most eight voices, engine and exhaust");
        frame.paused = true;
        engines.update(frame, kDt);
        std::vector<int16_t> quiet(2 * 4410);
        mixer.render(quiet.data(), 4410);
        mixer.render(quiet.data(), 4410);
        check(rms(quiet, 0, quiet.size()) == 0, "pause: silent");
    }
    const size_t second = 2 * 44100;
    const double idle = rms(pcm, second, 2 * second), fast = rms(pcm, 14 * second, 20 * second);
    check(top_gear >= 3, "run-up: up to gear " + std::to_string(top_gear));
    check(idle > 100 && fast > idle * 1.3, "run-up: idle " + str(idle) + ", driving " + str(fast));
    check(*std::max_element(rpm.begin(), rpm.end()) > 7000, "run-up: high revs");
    check(mixer.clipped() < pcm.size() / 500, "run-up: " + std::to_string(mixer.clipped()) + " values clipped");
    std::vector<int16_t> after(2 * 4410);
    mixer.render(after.data(), 4410);
    check(mixer.voice_count() == 0, "run-up: the voices end with the race");
    const std::string dir = path_join(exe_directory(), "../audio");
    make_directory(dir);
    write_wav(path_join(dir, "engine_run_up.wav"), 44100, 2, pcm.data(), pcm.size() / 2);
}

// A race with opponents: they sound only while they are near.
NFSU_TEST_DATA(audio_engine_opponents) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.autodrive = true;
    setup.opponent_cars = {"SKYLINE", "SUPRA", "CIVIC"};
    RaceSimulation sim(game_dir, setup);
    const CarCatalog catalog(game_dir);
    const std::vector<EngineCar> cars = app::engine_cars(sim, catalog.cars());
    check(cars.size() == 4 && cars[1].info.engine_volume > 0 && cars[1].info.nitrous_volume > 0,
          "opponents: every car has its record");
    Mixer mixer(44100);
    EngineSounds engines(mixer, game_dir, cars);
    EngineFrame frame;
    std::vector<int16_t> heard(2 * 735);  // the mixer drops stopped voices only while it renders
    for (int i = 0; i < 5 * 60; ++i) {
        sim.update(kDt);
        const Vehicle& v = *sim.racer(0).vehicle;
        CameraView camera;
        camera.target = v.position();
        camera.eye = v.position() - v.forward() * 6 + Vec3{0, 0, 2};
        app::fill_engine_frame(frame, sim, camera, EngineView::Outside);
        engines.update(frame, kDt);
        mixer.render(heard.data(), heard.size() / 2);
    }
    check(mixer.voice_count() > 8 && mixer.voice_count() <= 32,
          "opponents: voices of all cars, " + std::to_string(mixer.voice_count()));

    std::vector<int16_t> pcm(2 * 22050);
    bool audible = true;
    const auto level = [&](float meters) {
        frame.cars[0].drive.rpm = frame.cars[0].drive.throttle = frame.cars[0].drive.torque = 0;
        for (size_t k = 1; k < frame.cars.size(); ++k) {
            frame.cars[k].position = frame.cars[0].position + frame.look * (meters / 6.3f);
            frame.cars[k].audible = audible;
        }
        for (int i = 0; i < 60; ++i) engines.update(frame, kDt);
        mixer.render(pcm.data(), pcm.size() / 2);
        mixer.render(pcm.data(), pcm.size() / 2);
        return rms(pcm, 0, pcm.size());
    };
    const double close = level(5), away = level(300);
    audible = false;
    const double out = level(5);
    check(close > away * 1.2, "opponents: close " + str(close) + ", far " + str(away));
    check(std::fabs(out - away) < away * 0.2, "opponents: a car that is out is silent, " + str(out));
}
