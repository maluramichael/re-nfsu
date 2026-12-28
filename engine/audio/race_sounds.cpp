#include "audio/race_sounds.h"

#include <algorithm>
#include <cmath>

namespace nfsu::audio {
namespace {

constexpr float kShiftVolume = 21000 / 32767.0f;   // 0x6f4ef8
constexpr float kScrapeVolume = 20000 / 32767.0f;  // 0x6f4f28
constexpr float kWallHold = 0.15f;  // s, die eine Berührung nachwirkt (die Kontaktsuche meldet lückenhaft)

constexpr float kAudible = 0.01f;
constexpr float kAttack = 8.0f, kRelease = 6.0f;  // Lautstärkeänderung je Sekunde

}  // namespace

SampleRef menu_sample(MenuSound sound) {
    const int trigger = sound == MenuSound::Dialog ? 10 : static_cast<int>(sound);
    return {Bank::Common, static_cast<uint8_t>(trigger + 1)};
}

SoundCommand menu_command(MenuSound sound) {
    return {SoundOp::Shot, LoopChannel{}, menu_sample(sound), 0.8f, 1.0f};
}

std::vector<SampleRef> race_samples(bool drift) {
    std::vector<SampleRef> all = {menu_sample(MenuSound::Up), menu_sample(MenuSound::Select)};  // Countdown
    // Je Bank die höchste benutzte Platznummer: alle Plätze ab 1.
    const std::pair<Bank, int> used[] = {
        {Bank::Shift, 2},   {Bank::Skid, drift ? 5 : 4}, {Bank::Wind, 3},  {Bank::Impact, 42},
        {Bank::Scrape, 1},  {Bank::Nitrous, 3},          {Bank::Road, 12}, {Bank::Turbo, 4},
        {Bank::Exhaust, 5}, {Bank::Street, 13}};
    for (const auto& [bank, last] : used)
        for (int slot = 1; slot <= last; ++slot) all.push_back({bank, static_cast<uint8_t>(slot)});
    return all;
}

RaceSounds::RaceSounds(const RaceSoundCar& car, uint32_t seed, const std::vector<SoundSphere>& spheres,
                       const RaceSoundRules& rules)
    : nitrous_volume_(static_cast<float>(car.nitrous_volume) / static_cast<float>(kPatchFullVolume)),
      tyres_({car.tyre_level, car.drift}, rules.tyres, seed + 9),
      road_(seed),
      turbo_(car.turbo, car.turbo_peak, seed + 1),
      pops_(car.engine_level, seed + 2),
      street_(seed + 3),
      suspension_(rules.world_impact, seed + 4),
      objects_(spheres, seed + 5),
      wind_(spheres, rules.wind, seed + 7),
      props_(rules.street_props, seed + 6),
      hits_(rules.world_impact, seed + 8) {}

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

void RaceSounds::scrape(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    wall_hold_ = in.wall_contact ? kWallHold : (std::max)(0.0f, wall_hold_ - dt);
    const float volume = wall_hold_ > 0 && in.speed > 3.0f ? kScrapeVolume * (std::min)(1.0f, in.speed / 30.0f) : 0.0f;
    loop(LoopChannel::Scrape, {Bank::Scrape, 1}, volume, 1.0f, dt, out);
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
    scrape(in, dt, out);

    road_.update(in, out);
    turbo_.update(in, dt, out);
    pops_.update(in, dt, out);
    street_.update(in, dt, out);
    suspension_.update(in, dt, out);
    objects_.update(in, dt, out);
    wind_.update(in, dt, out);
    tunnel_.update(in, dt, out);
    props_.update(in, dt, out);
    hits_.update(in, dt, out);
    return out;
}

}  // namespace nfsu::audio
