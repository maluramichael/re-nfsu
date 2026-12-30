#include "audio/race_sounds.h"

#include <algorithm>
#include <cmath>

namespace nfsu::audio {
namespace {

constexpr float kShiftVolume = 21000 / 32767.0f;  // 0x6f4ef8

// Ids of the menu sounds in the order of MenuSound, from the code of Speed.exe 1.4 (docs/module-audio.md, "Menu
// sounds").
constexpr std::array<uint8_t, kMenuSounds> kMenuSoundIds = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x0a, 0x07,        // 0x4ccd20; refused: 0x505ed4
    0x30, 0x31,                                            // garage, 0x4cce70
    0x2c, 0x2d, 0x28,                                      // first career car, 0x4cce10
    0x29,                                                  // EA Trax, 0x746c18
    0x3b,                                                  // group of paints, 0x4db87a
    0x33, 0x34, 0x35, 0x36, 0x3d, 0x3e,                    // visual parts, 0x505f32
    0x41, 0x49, 0x42, 0x43, 0x44, 0x48, 0x45, 0x46, 0x47,  // performance parts, 0x50a2bc
};

constexpr float kAudible = 0.01f;
constexpr float kAttack = 8.0f, kRelease = 6.0f;  // Lautstärkeänderung je Sekunde

}  // namespace

SampleRef menu_sample(MenuSound sound) {
    // Id k below 0x12 is place k + 1 of FE_COMMON. The program of FE_MB (class PlayFrontEndSample) has its places 1 to
    // 37 at the ids 0x27 to 0x4b.
    constexpr int kFrontEndIds = 0x12, kBeforeFirstPlace = 0x26;
    const int id = kMenuSoundIds[static_cast<size_t>(sound)];
    if (id < kFrontEndIds) return {Bank::Common, static_cast<uint8_t>(id + 1)};
    return {Bank::FrontEnd, static_cast<uint8_t>(id - kBeforeFirstPlace)};
}

SoundCommand menu_command(MenuSound sound) {
    return {SoundOp::Shot, LoopChannel{}, menu_sample(sound), 0.8f, 1.0f};
}

std::vector<SampleRef> race_samples(bool drift) {
    std::vector<SampleRef> all = {menu_sample(MenuSound::Up), menu_sample(MenuSound::Select)};  // Countdown
    // Je Bank die höchste benutzte Platznummer: alle Plätze ab 1.
    const std::pair<Bank, int> used[] = {
        {Bank::Shift, 2},   {Bank::Skid, drift ? 5 : 4}, {Bank::Wind, 3},  {Bank::Impact, 42},
        {Bank::Scrape, 1},  {Bank::Nitrous, 3},          {Bank::Road, 16}, {Bank::Turbo, 4},
        {Bank::Exhaust, 5}, {Bank::Street, 13}};
    for (const auto& [bank, last] : used)
        for (int slot = 1; slot <= last; ++slot) all.push_back({bank, static_cast<uint8_t>(slot)});
    return all;
}

RaceSounds::RaceSounds(const RaceSoundCar& car, uint32_t seed, const std::vector<SoundSphere>& spheres,
                       const RaceSoundRules& rules)
    : nitrous_volume_(static_cast<float>(car.nitrous_volume) / static_cast<float>(kPatchFullVolume)),
      tyres_({car.tyre_level, car.drift}, rules.tyres, seed + 9),
      road_(rules.road, seed),
      turbo_(car.turbo, rules.turbo, seed + 1),
      pops_(car.engine_level, seed + 2),
      street_(seed + 3),
      suspension_(rules.world_impact, seed + 4),
      objects_(spheres, seed + 5),
      wind_(spheres, rules.wind, seed + 7),
      props_(rules.street_props, seed + 6),
      hits_(rules.world_impact, seed + 8),
      scrape_(rules.scrape, seed + 11) {}

void RaceSounds::loop(LoopChannel channel, SampleRef sample, float target, float pitch, float dt,
                      std::vector<SoundCommand>& out) {
    Loop& l = loops_[static_cast<size_t>(channel)];
    if (target > l.volume)
        l.volume = (std::min)(target, l.volume + kAttack * dt);
    else
        l.volume = (std::max)(target, l.volume - kRelease * dt);
    if (!l.on) {
        if (l.volume <= kAudible) return;
        l.on = true;
        out.push_back({SoundOp::Start, channel, sample, l.volume, pitch});
        return;
    }
    if (l.volume <= kAudible && target <= kAudible) {
        l.on = false;
        l.volume = 0;
        out.push_back({SoundOp::Stop, channel, sample, 0, 1});
        return;
    }
    out.push_back({SoundOp::Set, channel, sample, l.volume, pitch});
}

void RaceSounds::shot(SampleRef sample, float volume, std::vector<SoundCommand>& out) const {
    out.push_back({SoundOp::Shot, LoopChannel{}, sample, std::clamp(volume, 0.0f, 1.0f), 1.0f});
}

std::vector<SoundCommand> RaceSounds::update(const RaceSoundInput& in, float dt) {
    std::vector<SoundCommand> out;
    if (first_) {
        shifting_ = in.shifting;
        nitrous_ = in.nitrous;
        first_ = false;
    }
    if (in.paused) {
        // Pause: Schleifen verstummen, laufen aber weiter; Flanken warten bis zur Fortsetzung.
        for (int k = 0; k < kLoopChannels; ++k)
            if (loops_[static_cast<size_t>(k)].on) out.push_back({SoundOp::Set, static_cast<LoopChannel>(k), {}, 0, 1});
        tyres_.mute(out);
        road_.mute(out);
        turbo_.mute(out);
        street_.mute(out);
        suspension_.mute(out);
        objects_.mute(out);
        wind_.mute(out);
        tunnel_.mute(out);
        props_.mute(out);
        hits_.mute(out);
        scrape_.mute(out);
        return out;
    }
    if (in.countdown > 0) shot(menu_sample(MenuSound::Up), 0.6f, out);  // Annahme, siehe Doku
    if (in.go) shot(menu_sample(MenuSound::Select), 0.7f, out);

    // Schalten: FX_SHIFTING_01 mit Index 1 beim Auskuppeln (PlayDisengageSnd 0x528d70), 0 beim Einkuppeln
    // (PlayEngageSnd 0x528f80); Index k auf Platz k + 1 (Annahme).
    if (in.shifting != shifting_) shot({Bank::Shift, static_cast<uint8_t>(in.shifting ? 2 : 1)}, kShiftVolume, out);
    shifting_ = in.shifting;

    // Nitro: Schleife solange er brennt (EAXTunerCar::UpdateNitrous 0x5278e0 startet und stoppt FX_NITROUS_01),
    // Platz 1 Schleife, 3 beim Zünden, 2 am Ende (Wahl der Einzeltöne ist Annahme).
    if (in.nitrous != nitrous_) shot({Bank::Nitrous, static_cast<uint8_t>(in.nitrous ? 3 : 2)}, nitrous_volume_, out);
    nitrous_ = in.nitrous;
    loop(LoopChannel::Nitrous, {Bank::Nitrous, 1}, in.nitrous ? nitrous_volume_ : 0.0f, 1.0f, dt, out);

    tyres_.update(in, dt, out);
    road_.update(in, dt, out);
    turbo_.update(in, dt, out);
    pops_.update(in, dt, out);
    street_.update(in, dt, out);
    suspension_.update(in, dt, out);
    objects_.update(in, dt, out);
    wind_.update(in, dt, out);
    tunnel_.update(in, dt, out);
    props_.update(in, dt, out);
    hits_.update(in, dt, out);
    scrape_.update(in, dt, out);
    return out;
}

}  // namespace nfsu::audio
