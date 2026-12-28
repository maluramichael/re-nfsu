// The tyres (engine/audio/tyre_sounds.h): how strong the wheels of a side slip, and which sample the program in the
// bank of the player's copy makes of it.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "audio/sound_patch.h"
#include "audio/tyre_sounds.h"
#include "check.h"
#include "core/file.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// On asphalt along x, the wheels in the order of the car: front left, front right, rear right, rear left.
RaceSoundInput driving(float speed) {
    RaceSoundInput in;
    in.speed = speed;
    in.velocity = {speed, 0, 0};
    for (size_t k = 0; k < in.wheels.size(); ++k) {
        in.wheels[k].grounded = true;
        in.wheels[k].left = k == 0 || k == 3;
        in.wheels[k].front = k < 2;
        in.wheels[k].surface = 1;
    }
    return in;
}

// The car points degrees to the left of its way, all tyres at their limit.
RaceSoundInput sliding(float speed, float degrees) {
    const float angle = degrees / 57.29578f;
    RaceSoundInput in = driving(speed);
    in.velocity = {speed * std::cos(angle), -speed * std::sin(angle), 0};
    for (WheelSound& w : in.wheels) w.grip_use = 1;
    return in;
}

std::vector<SoundCommand> run(TyreSounds& tyres, const RaceSoundInput& in, double seconds) {
    std::vector<SoundCommand> last;
    for (int i = 0; i < static_cast<int>(std::lround(seconds / kDt)); ++i) {
        last.clear();
        tyres.update(in, kDt, last);
    }
    return last;
}

std::string text(const SkidStrength& s) {
    return std::to_string(s.spin) + ", " + std::to_string(s.slide) + ", " + std::to_string(s.brake);
}

enum class CarSide { Left, Right };

float loudest(const std::vector<SoundCommand>& all, CarSide side) {
    float volume = 0;
    for (const SoundCommand& c : all)
        if (c.op != SoundOp::Stop && (c.channel < LoopChannel::Skid6) == (side == CarSide::Left))
            volume = (std::max)(volume, c.volume);
    return volume;
}

struct Skid {
    int spin = 0, slide = 0, brake = 0;
    int mph = 60;
};

// Volume per place of the bank after two seconds, index = place.
std::array<int, 6> places(const std::shared_ptr<const SoundPatch>& patch, bool drift, const Skid& skid) {
    PatchState s(patch);
    for (const SkidParam p : {SkidParam::VolumeA, SkidParam::VolumeB, SkidParam::VolumeC}) s.set(p, kPatchFullVolume);
    for (const SkidParam p : {SkidParam::PitchA, SkidParam::PitchB, SkidParam::PitchC}) s.set(p, kPatchPitchUnit);
    s.set(SkidParam::Drift, drift ? 1 : 0);
    s.set(SkidParam::Spin, skid.spin);
    s.set(SkidParam::Slide, skid.slide);
    s.set(SkidParam::Brake, skid.brake);
    s.set(SkidParam::Speed, skid.mph);
    s.advance(2);
    std::array<int, 6> volumes{};
    for (const PatchVoice& v : s.voices())
        if (v.on) volumes.at(static_cast<size_t>(v.slot)) = v.volume;
    return volumes;
}

struct SkidBank {
    const char* name;
    bool drift;
};
constexpr SkidBank kBanks[] = {
    {"SKID_PAV", false}, {"SKID_PAV2", false}, {"SKIDS_DRIFT", true}, {"SKIDS_DRIFT2", true}};

std::shared_ptr<const SoundPatch> load(const std::string& game_dir, const SkidBank& bank) {
    return SoundPatch::load(path_join(game_dir, std::string("Sound/SKIDS/") + bank.name + "_MB.abk"), "FX_SKID");
}

// One sample of the bank that sounds as loud as the car slides, silent for the rest.
std::shared_ptr<const SoundPatch> plain_tyres() {
    nfsu::test::SoundModule m;
    const uint32_t params = m.params(14);
    const uint32_t product = params + 14 * 4, voice = product + 3 * 4;
    m.wire(params + 4 * static_cast<uint32_t>(SkidParam::Azimuth), voice + 0x3c);
    m.wire(params, product + 4);
    m.wire(params + 4 * static_cast<uint32_t>(SkidParam::Slide), product + 8);
    m.node(35, {0x3a800000, 0, 0});  // 1 / 1024
    m.store(voice + 0x30);
    m.voice({3});
    return m.patch();
}

}  // namespace

NFSU_TEST(audio_tyres_wheelspin) {
    TyreSounds tyres({}, nullptr, 1);
    run(tyres, driving(30), 1);
    check(tyres.left().spin == 0 && tyres.left().slide == 0 && tyres.left().brake == 0,
          "tyres: rolling is silent, " + text(tyres.left()));
    RaceSoundInput in = driving(5);
    in.wheels[3].slip_long = 3;
    run(tyres, in, 0.02f);
    const int first = tyres.left().spin;
    run(tyres, in, 1);
    check(first > 0 && first < tyres.left().spin, "tyres: the strength is a mean of a few frames");
    check(tyres.left().spin > 400 && tyres.left().spin < 500 && tyres.right().spin == 0,
          "tyres: 3 m/s of wheelspin on the left side only, " + text(tyres.left()));
    in.wheels[3].slip_long = 20;
    run(tyres, in, 1);
    check(tyres.left().spin == 1024, "tyres: wheelspin at its most, " + text(tyres.left()));
    in.wheels[3].grounded = false;
    run(tyres, in, 1);
    check(tyres.left().spin == 0, "tyres: a wheel in the air makes no sound");
}

NFSU_TEST(audio_tyres_slide) {
    TyreSounds tyres({}, nullptr, 1);
    run(tyres, sliding(30, 2), 1);
    const int straight = tyres.right().slide;
    run(tyres, sliding(30, 20), 1);
    check(tyres.right().slide > 5 * straight && tyres.right().slide > 600,
          "tyres: the slide grows with the angle, " + std::to_string(straight) + " to " + text(tyres.right()));
    check(std::abs(tyres.right().slide - 2 * tyres.left().slide) <= 1,
          "tyres: the side the car slides to is twice as loud, " + text(tyres.left()));
    run(tyres, sliding(30, -20), 1);
    check(tyres.left().slide > tyres.right().slide, "tyres: to the other side the other way round");

    TyreSounds fresh({}, nullptr, 1);
    run(fresh, sliding(30, 20), 0.14f);
    const int before = fresh.right().slide;
    run(fresh, sliding(30, 20), 0.1f);
    check(fresh.right().slide > before, "tyres: a tyre at its limit is heard after 0.15 s");
}

NFSU_TEST(audio_tyres_brake) {
    TyreSounds tyres({}, nullptr, 1);
    RaceSoundInput in = driving(20);
    for (WheelSound& w : in.wheels) {
        w.slip_long = -8;
        w.slip_side = 3;
    }
    run(tyres, in, 1);
    check(tyres.left().brake == 0, "tyres: held wheels are heard with the brake only");
    in.braking = 1;
    run(tyres, in, 1);
    check(tyres.left().brake > 200 && tyres.left().brake == tyres.right().brake,
          "tyres: braking, " + text(tyres.left()));
}

NFSU_TEST(audio_tyres_sides) {
    TyreSounds tyres({}, plain_tyres(), 1);
    std::vector<SoundCommand> c = run(tyres, sliding(30, 20), 1);
    check(loudest(c, CarSide::Right) > 1.8f * loudest(c, CarSide::Left) && loudest(c, CarSide::Left) > 0.05f,
          "tyres: each side has a voice of its own");
    const bool sides = std::all_of(
        c.begin(), c.end(), [](const SoundCommand& x) { return (x.channel < LoopChannel::Skid6) == (x.pan < 0); });
    check(sides, "tyres: each side comes from its side");

    RaceSoundInput grass = sliding(30, 20);
    for (WheelSound& w : grass.wheels) w.surface = 9;
    const float road = loudest(c, CarSide::Right), soft = loudest(run(tyres, grass, 1), CarSide::Right);
    check(std::fabs(soft / road - 11579 / 32767.f) < 0.01f, "tyres: quieter on loose ground, not silent");
    for (size_t k = 0; k < 2; ++k) grass.wheels[k].surface = 1;
    check(std::fabs(loudest(run(tyres, grass, 1), CarSide::Right) - soft) < 0.001f,
          "tyres: the ground counts once both wheels of a side are on it");

    c.clear();
    tyres.mute(c);
    check(c.size() == 2 && loudest(c, CarSide::Right) == 0, "tyres: silent in a pause");
    TyreSounds none({}, nullptr, 1);
    check(run(none, sliding(30, 20), 1).empty(), "tyres: silent without the program of the bank");
}

// Which sample sounds for what, the same in all four banks: place 1 for wheelspin, 2 for braking, from 3 on the slide.
NFSU_TEST_DATA(audio_tyre_samples) {
    for (const SkidBank& bank : kBanks) {
        const auto patch = load(game_dir, bank);
        const std::string name = std::string(bank.name) + ": ";
        check(patch->voice_count() == size_t{bank.drift ? 5u : 4u}, name + "one voice per sample");
        const auto rolling = places(patch, bank.drift, {});
        check(*std::max_element(rolling.begin(), rolling.end()) < 0.01 * kPatchFullVolume, name + "rolling is silent");
        const auto little = places(patch, bank.drift, {256, 0, 0, 20}),
                   much = places(patch, bank.drift, {1024, 0, 0, 20});
        check(little[1] > 0 && much[1] > 1.5 * little[1] && much[2] == 0, name + "wheelspin at place 1");
        const auto brake = places(patch, bank.drift, {0, 0, 512, 60});
        check(brake[2] > 0.4 * kPatchFullVolume && brake[1] == 0, name + "braking at place 2");
        const auto light = places(patch, bank.drift, {0, 128, 0, 60}),
                   hard = places(patch, bank.drift, {0, 1024, 0, 60});
        const size_t last = bank.drift ? 5 : 4;
        check(light[3] > 0 && light[last] == 0, name + "a light slide at place 3");
        check(hard[3] == 0 && hard[last] > 0.9 * kPatchFullVolume, name + "a hard slide at the last place");
        const auto resting = places(patch, bank.drift, {0, 1024, 0, 0});
        check(*std::max_element(resting.begin(), resting.end()) == 0, name + "at rest no slide");
    }
}

// The wave of node 28 moves the pitch of the wheelspin in the drift banks.
NFSU_TEST_DATA(audio_tyre_pitch) {
    const auto range = [&](const SkidBank& bank) {
        PatchState s(load(game_dir, bank));
        s.set(SkidParam::VolumeA, kPatchFullVolume);
        for (const SkidParam p : {SkidParam::PitchA, SkidParam::PitchB, SkidParam::PitchC}) s.set(p, kPatchPitchUnit);
        s.set(SkidParam::Drift, bank.drift ? 1 : 0);
        s.set(SkidParam::Spin, 800);
        s.set(SkidParam::Speed, 20);
        s.advance(1);
        int low = 0xffff, high = 0;
        for (int i = 0; i < 300; ++i) {
            s.advance(0.01f);
            const PatchVoice& v = *std::find_if(s.voices().begin(), s.voices().end(),
                                                [](const PatchVoice& voice) { return voice.slot == 1; });
            low = (std::min)(low, v.pitch), high = (std::max)(high, v.pitch);
        }
        return high - low;
    };
    check(range(kBanks[0]) > 0 || range(kBanks[2]) > 0, "tyres: the pitch is not the same all the time, " +
                                                            std::to_string(range(kBanks[0])) + " and " +
                                                            std::to_string(range(kBanks[2])));
}
