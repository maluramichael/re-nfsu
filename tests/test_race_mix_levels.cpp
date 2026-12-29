// Levels per class of sounds and state of the race (engine/audio/race_mix.h). The numbers are those of Speed.exe 1.4
// US, table 0x743c98, filled by 0x536df0.
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "audio/menu_mix.h"
#include "audio/mixer.h"
#include "audio/race_mix.h"
#include "audio/race_sounds.h"
#include "audio/sound_bank.h"
#include "check.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

enum class Place { Street, Tunnel };
enum class Bottle { Closed, Open };
enum class Menu { Quiet, Speaking };

RaceSoundInput driving(Place place = Place::Street, Bottle nitrous = Bottle::Closed) {
    RaceSoundInput in;
    in.speed = 30;
    in.rpm = 5000;
    in.gear = 4;
    in.tunnel.inside = place == Place::Tunnel;
    in.nitrous = nitrous == Bottle::Open;
    return in;
}

RaceSoundInput flat_out() {
    RaceSoundInput in = driving();
    in.speed = 70;
    in.rpm = 7000;
    in.gear = 6;
    return in;
}

void run(RaceMix& mix, const RaceSoundInput& in, double seconds) {
    for (int i = 0; i < static_cast<int>(std::lround(seconds / kDt)); ++i) mix.update(in, kDt);
}

bool near_level(const RaceMix& mix, SoundClass c, float of_7fff) {
    return std::fabs(mix.level(c) - of_7fff / 32767) < 0.0005f;
}

bool levels(const RaceMix& mix, float engine, float road, float hits) {
    return near_level(mix, SoundClass::Engine, engine) && near_level(mix, SoundClass::Road, road) &&
           near_level(mix, SoundClass::Hits, hits);
}

// Left and right of a mono sound at full scale.
std::vector<float> sides(float pan) {
    auto flat = std::make_shared<PcmSound>();
    flat->rate = 44100;
    flat->samples.assign(4410, 10000);
    Mixer mixer(44100);
    mixer.play(std::make_unique<SampleSource>(flat, true), 1.0f)->set_pan(pan);
    std::vector<int16_t> out(200);
    mixer.render(out.data(), 100);
    mixer.render(out.data(), 100);
    return {static_cast<float>(out[198]) / 10000, static_cast<float>(out[199]) / 10000};
}

}  // namespace

NFSU_TEST(audio_mix_levels) {
    RaceMix mix;
    run(mix, driving(), 1);
    check(mix.state() == MixState::Road && levels(mix, 18000, 24500, 26500), "ordinary race: state 3 (0x51f8d1)");
    check(near_level(mix, SoundClass::Opponents, 0x3fe6), "a class without a level of its own: 0x3fe6 (0x536d00)");
    run(mix, driving(Place::Tunnel), 1);
    check(mix.state() == MixState::Tunnel && levels(mix, 22500, 20000, 28500), "tunnel: state 4 (0x52b752)");
    run(mix, driving(), 1);
    run(mix, driving(Place::Street, Bottle::Open), 1);
    check(mix.state() == MixState::Nitrous && levels(mix, 16000, 16000, 20500), "nitrous: state 5 (0x5279b6)");
    check(near_level(mix, SoundClass::Nitrous, 32767), "nitrous: its own sound is at full level");
    check(levels(RaceMix(MixState::Drift), 13500, 22000, 32767), "drift: state 1");
    check(levels(RaceMix(MixState::Drag), 21000, 29500, 29500), "drag: state 2");
    check(near_level(RaceMix(MixState::Drag), SoundClass::SpecialStreams, 32767) &&
              near_level(mix, SoundClass::SpecialStreams, 31500),
          "the special streams: full in a drag race, 31500 under nitrous (0x53d7b0)");
}

NFSU_TEST(audio_mix_priorities) {
    RaceMix mix;
    run(mix, driving(Place::Tunnel), 1);
    run(mix, driving(Place::Tunnel, Bottle::Open), 1);
    check(mix.state() == MixState::Nitrous, "nitrous in a tunnel: nitrous wins");
    run(mix, driving(Place::Tunnel), 1);
    check(mix.state() == MixState::Tunnel, "nitrous over: the tunnel holds again");
    run(mix, driving(), 1);
    check(mix.state() == MixState::Road, "out of the tunnel: the race");

    run(mix, driving(Place::Street, Bottle::Open), 1);
    run(mix, driving(Place::Tunnel, Bottle::Open), 1);
    run(mix, driving(Place::Tunnel), 1);
    check(mix.state() == MixState::Road, "a tunnel that begins under nitrous is dropped (0x5368b0)");
}

NFSU_TEST(audio_mix_fades) {
    RaceMix mix;
    run(mix, driving(), 1);
    run(mix, driving(Place::Tunnel), 0.05);
    check(levels(mix, 20250, 22250, 27500), "into a tunnel: half way after half of 0.1 s");
    run(mix, driving(Place::Tunnel), 1);
    run(mix, driving(), 0.15);
    check(levels(mix, 20250, 22250, 27500), "out of it: half way after half of 0.3 s");
    run(mix, driving(), 1);
    RaceSoundInput paused = driving(Place::Tunnel);
    paused.paused = true;
    run(mix, paused, 1);
    check(mix.state() == MixState::Road, "pause: nothing moves");
}

NFSU_TEST(audio_mix_high_speed) {
    RaceMix mix;
    run(mix, flat_out(), 5.9);
    check(mix.state() == MixState::Road, "high speed: not in the first 6 s after a gear change (0x52c200)");
    run(mix, flat_out(), 0.2);
    check(mix.state() == MixState::HighSpeed, "high speed: then state 10 (0x52c26c)");
    run(mix, flat_out(), 5.1);
    check(levels(mix, 14500, 32500, 28500), "high speed: its levels after 5 s");
    RaceSoundInput slower = flat_out();
    slower.speed = 60;
    run(mix, slower, 0.1);
    check(mix.state() == MixState::Road, "high speed: over below 150 mph");
    RaceSoundInput fourth = flat_out();
    fourth.gear = 5;
    run(mix, fourth, 8);
    check(mix.state() == MixState::Road, "high speed: not in fourth gear");
}

NFSU_TEST(audio_mix_standing) {
    RaceSoundInput car = driving();
    car.speed = 2;  // 4.5 mph
    RaceMix mix;
    run(mix, car, 5);
    check(mix.state() == MixState::Road, "standing: not before the race clock runs (0x52c316)");
    car.race_time = 2.9;
    run(mix, car, 1);
    check(mix.state() == MixState::Road, "standing: not in the first 3 s of the race");
    car.race_time = 10;
    run(mix, car, 0.1);
    check(mix.state() == MixState::Standing, "standing: then state 11 (0x52c33d)");
    run(mix, car, 1.4);
    check(levels(mix, 13750, 22000, 22500), "standing: half way after half of 3 s");
    run(mix, car, 2);
    check(levels(mix, 9500, 19500, 18500), "standing: its levels after 3 s");
    car.tunnel.inside = true;
    run(mix, car, 1);
    check(mix.state() == MixState::Tunnel, "standing in a tunnel: the tunnel is more important");
    car.tunnel.inside = false;
    run(mix, car, 0.1);
    check(mix.state() == MixState::Standing, "standing: asks again in every frame");
    car.speed = 3;  // 6.7 mph
    run(mix, car, 0.1);
    check(mix.state() == MixState::Road, "standing: over above 6 mph (0x52c34e)");
    car.speed = 2;
    run(mix, car, 2.9);
    check(mix.state() == MixState::Road, "standing: only after 3 s in one go");
}

NFSU_TEST(audio_mix_special_camera) {
    RaceSoundInput flying = flat_out();
    flying.nitrous = true;
    RaceMix mix;
    run(mix, flying, 1);
    flying.special_camera = true;
    run(mix, flying, 0.05);
    check(mix.state() == MixState::SpecialCamera && levels(mix, 22000, 24000, 28500),
          "jump or crash camera: state 7 at once, over nitrous (0x52c38f)");
    flying.special_camera = false;
    run(mix, flying, 0.1);
    check(mix.state() == MixState::Nitrous && levels(mix, 19000, 20000, 24500),
          "camera over: nitrous again, half way after half of 0.2 s (0x52c377)");
}

NFSU_TEST(audio_mix_music_slider) {
    const std::vector<SoundClass> behind{SoundClass::Wind, SoundClass::Road, SoundClass::City, SoundClass::CityNoise};
    const std::vector<SoundClass> front{SoundClass::Impacts, SoundClass::Passing};
    const auto share = [](MixState race, SoundClass c, float slider) {
        RaceMix mix(race);
        const float without_music = mix.level(c);
        mix.set_music_slider(slider);
        return mix.level(c) / without_music;
    };
    for (const SoundClass c : behind) {
        check(std::fabs(share(MixState::Road, c, 0.9f) - 0.0123f) < 0.0002f, "behind the music: at its default of 0.9");
        check(std::fabs(share(MixState::Road, c, 0.5f) - 0.2929f) < 0.0002f, "behind the music: half way");
        check(share(MixState::Drift, c, 0.9f) == 1 && share(MixState::Drag, c, 0.9f) == 1, "drift and drag: full");
    }
    for (const SoundClass c : front) {
        check(std::fabs(share(MixState::Road, c, 1) - 32767 / 22000.f) < 0.0002f, "in front of it: full music");
        check(share(MixState::Drift, c, 1) == 1, "drift: the slider changes nothing");
    }
    RaceMix mix;
    check(near_level(mix, SoundClass::Impacts, 26500 * 22000 / 32767.f), "music off: hits at 22000 (0x536679)");
    mix.set_music_slider(1);
    check(near_level(mix, SoundClass::Hits, 26500) && near_level(mix, SoundClass::RoadEdges, 24500) &&
              near_level(mix, SoundClass::Engine, 18000) && near_level(mix, SoundClass::SpecialStreams, 32500),
          "scraping, the edge of a surface, the engine and the train do not follow the slider");
}

NFSU_TEST(audio_mix_classes_of_commands) {
    RaceSoundInput in = driving();
    PropHitSound prop;
    prop.speed = prop.car_speed = 15;
    prop.by_player = true;
    in.prop_hits.push_back(prop);
    RaceSounds sounds(RaceSoundCar{}, 1);
    int impacts = 0;
    for (const SoundCommand& c : sounds.update(in, kDt))
        if (c.sample.bank == Bank::Impact && c.sound_class == SoundClass::Impacts) ++impacts;
    check(impacts == 1, "a hit on a street prop belongs to the hits that follow the slider");
}

NFSU_TEST(audio_mix_menu_speech) {
    const auto pass = [](MenuMix& mix, Menu menu, float slider, double seconds) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds / kDt)); ++i)
            mix.update(menu == Menu::Speaking, slider, kDt);
        return mix.music() * 32767;
    };
    MenuMix mix;
    check(pass(mix, Menu::Quiet, 0.9f, 1) == 32767, "menu: the music at full level, state 0");
    check(std::fabs(pass(mix, Menu::Speaking, 0.9f, 0.3) - 6300) < 1,
          "speech: state 9, the music at 6300 after 0.25 s (0x51c8ce)");
    check(std::fabs(pass(mix, Menu::Quiet, 0.9f, 1) - 19533.5f) < 1,
          "speech over: half way back after half of 2 s (0x51d4bd)");
    check(pass(mix, Menu::Quiet, 0.9f, 1.1) == 32767, "speech over: full level");
    check(pass(mix, Menu::Speaking, 0.2f, 1) == 32767, "speech slider at 0.2: the music stays (0x6cc960)");
}

NFSU_TEST(audio_mix_reaches_voices) {
    auto flat = std::make_shared<PcmSound>();
    flat->rate = 44100;
    flat->channels = 2;
    flat->samples.assign(8820, 10000);
    Mixer mixer(44100);
    RaceMix mix;
    mix.apply(mixer);
    mixer.play(std::make_unique<SampleSource>(flat, true), 1.0f, SoundGroup::Engine, SoundClass::Engine);
    std::vector<int16_t> out(200);
    const auto level = [&] {
        mixer.render(out.data(), 100);
        mixer.render(out.data(), 100);
        return int(out[198]);
    };
    check(std::abs(level() - 5493) <= 1, "race: the engine at 18000 of 32767");
    run(mix, driving(Place::Tunnel), 1);
    mix.apply(mixer);
    check(std::abs(level() - 6867) <= 1, "tunnel: a sound that runs already follows, 22500 of 32767");
    mixer.reset_class_levels();
    check(level() == 10000, "after the race: full level");
}

NFSU_TEST(audio_mono_pan) {
    const std::vector<float> middle = sides(0), left = sides(-1);
    check(std::fabs(middle[0] - 0.7071f) < 0.001f && middle[0] == middle[1], "middle: 0.707 on both sides (0x6533c0)");
    check(std::fabs(left[0] - 1) < 0.001f && left[1] == 0, "left: all of it on the left");
}
