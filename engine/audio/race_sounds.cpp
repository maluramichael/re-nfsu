#include "audio/race_sounds.h"

#include <algorithm>
#include <cmath>

namespace nfsu::audio {
namespace {

// Reifen: Verstärkung und Obergrenze des Schlupfs aus EAXTires::GenerateSkidNoise 0x52d010 (Tabellen 0x6b64b8
// längs, 0x6b64e8 quer), Anlaufzeit 0x6b6528. Voll ist der Ton beim Schlupf Obergrenze / Verstärkung.
constexpr float kSpinGain = 1.81f, kSpinMax = 11.0f;
constexpr float kSideGain = 1.21f, kSideMax = 9.0f;
constexpr float kSkidDelay = 0.15f;
constexpr float kSkidDeadZone = 2.0f;  // m/s, darunter still (eigener Wert)
constexpr float kSkidVolume = 0.35f;
// Stöße (eigene Werte, t*m/s): ab kImpactMin hörbar, ab kImpactMedium und kImpactHeavy die nächste Probe.
constexpr float kImpactMin = 2.0f, kImpactMedium = 6.0f, kImpactHeavy = 14.0f;
constexpr float kImpactRepeat = 0.25f;  // s Pause zwischen zwei Stößen
constexpr float kWallHold = 0.15f;      // s, die eine Berührung nachwirkt (die Kontaktsuche meldet lückenhaft)

constexpr float kAudible = 0.01f;
constexpr float kAttack = 8.0f, kRelease = 6.0f;  // Lautstärkeänderung je Sekunde

bool loose(int surface) {
    return surface == 8 || surface == 9;
}

float skid_level(float slip, float gain, float max) {
    const float full = max / gain;
    return std::clamp((std::fabs(slip) - kSkidDeadZone) / (full - kSkidDeadZone), 0.0f, 1.0f);
}

// Samples of IMPACT_WORLD: the original takes 0..2, 5..8 or 9..11 in turn by the side of the car that was hit
// (0x531f60, 0x531d10). Here by strength (assumption).
constexpr uint8_t kWallSlot = kWorldImpactSlot, kCarSlot = kWorldImpactSlot + 5;

uint8_t impact_slot(float impulse, uint8_t first) {
    return static_cast<uint8_t>(first + (impulse >= kImpactHeavy ? 2 : impulse >= kImpactMedium ? 1 : 0));
}

}  // namespace

SampleRef menu_sample(MenuSound sound) {
    const int trigger = sound == MenuSound::Dialog ? 10 : static_cast<int>(sound);
    return {Bank::Common, static_cast<uint8_t>(trigger + 1)};
}

SoundCommand menu_command(MenuSound sound) {
    return {SoundOp::Shot, LoopChannel{}, menu_sample(sound), 0.8f, 1.0f};
}

std::vector<SampleRef> race_samples() {
    std::vector<SampleRef> all = {menu_sample(MenuSound::Up), menu_sample(MenuSound::Select)};  // Countdown
    // Je Bank die höchste benutzte Platznummer: alle Plätze ab 1.
    const std::pair<Bank, int> used[] = {{Bank::Shift, 2},   {Bank::Skid, 2},    {Bank::Wind, 3},  {Bank::Impact, 42},
                                         {Bank::Scrape, 1},  {Bank::Nitrous, 3}, {Bank::Road, 12}, {Bank::Turbo, 4},
                                         {Bank::Exhaust, 5}, {Bank::Street, 13}};
    for (const auto& [bank, last] : used)
        for (int slot = 1; slot <= last; ++slot) all.push_back({bank, static_cast<uint8_t>(slot)});
    return all;
}

RaceSounds::RaceSounds(const RaceSoundCar& car, uint32_t seed, const std::vector<SoundSphere>& spheres,
                       const RaceSoundRules& rules)
    : road_(seed),
      turbo_(car.turbo, car.turbo_peak, seed + 1),
      pops_(car.engine_level, seed + 2),
      street_(seed + 3),
      suspension_(rules.world_impact, seed + 4),
      objects_(spheres, seed + 5),
      wind_(spheres, rules.wind, seed + 7),
      props_(rules.street_props, seed + 6) {}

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

// Bank nach Rennart und Reifenstufe (Namenstabelle 0x6f7f88); Platz 1 fürs Quietschen quer, 2 für durchdrehende
// und blockierte Räder (Wahl der Plätze ist Annahme).
void RaceSounds::tyres(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    float side = 0, spin = 0;
    for (const WheelSound& w : in.wheels) {
        if (!w.grounded || loose(w.surface)) continue;
        side = (std::max)(side, skid_level(w.slip_side, kSideGain, kSideMax));
        spin = (std::max)(spin, skid_level(w.slip_long, kSpinGain, kSpinMax));
    }
    side_for_ = side > 0 ? side_for_ + dt : 0;
    spin_for_ = spin > 0 ? spin_for_ + dt : 0;
    const float side_target = side_for_ >= kSkidDelay ? kSkidVolume * std::sqrt(side) : 0.0f;
    const float spin_target = spin_for_ >= kSkidDelay ? kSkidVolume * std::sqrt(spin) : 0.0f;
    loop(LoopChannel::SkidSide, {Bank::Skid, 1}, side_target, 0.95f + 0.1f * side, dt, out);
    loop(LoopChannel::SkidSpin, {Bank::Skid, 2}, spin_target, 0.95f + 0.1f * spin, dt, out);
}

void RaceSounds::collisions(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    impact_cooldown_ = (std::max)(0.0f, impact_cooldown_ - dt);
    const bool touching_before = wall_hold_ > 0;
    wall_hold_ = in.wall_contact ? kWallHold : (std::max)(0.0f, wall_hold_ - dt);
    if (impact_cooldown_ <= 0) {
        // Beim Schleifen entlang der Wand kommen kleine Stöße in jedem Schritt: nur ein harter zählt dann neu.
        const bool wall = in.wall_impact >= (touching_before ? kImpactMedium : kImpactMin);
        const bool car = in.car_impact >= kImpactMin;
        const float j = (std::max)(wall ? in.wall_impact : 0.0f, car ? in.car_impact : 0.0f);
        if (wall || car) {
            const bool from_car = car && in.car_impact >= (wall ? in.wall_impact : 0.0f);
            shot({Bank::Impact, impact_slot(j, from_car ? kCarSlot : kWallSlot)}, (std::min)(0.65f, 0.25f + j / 40.0f),
                 out);
            impact_cooldown_ = kImpactRepeat;
        }
    }
    const float scrape = wall_hold_ > 0 && in.speed > 3.0f ? 0.4f * (std::min)(1.0f, in.speed / 30.0f) : 0.0f;
    loop(LoopChannel::Scrape, {Bank::Scrape, 1}, scrape, 1.0f, dt, out);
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
        road_.mute(out);
        turbo_.mute(out);
        street_.mute(out);
        suspension_.mute(out);
        objects_.mute(out);
        wind_.mute(out);
        tunnel_.mute(out);
        props_.mute(out);
        return out;
    }
    if (in.countdown > 0) shot(menu_sample(MenuSound::Up), 0.6f, out);  // Annahme, siehe Doku
    if (in.go) shot(menu_sample(MenuSound::Select), 0.7f, out);

    // Schalten: FX_SHIFTING_01 mit Index 1 beim Auskuppeln (PlayDisengageSnd 0x528d70), 0 beim Einkuppeln
    // (PlayEngageSnd 0x528f80); Index k auf Platz k + 1 (Annahme).
    if (in.shifting != shifting_) shot({Bank::Shift, static_cast<uint8_t>(in.shifting ? 2 : 1)}, 0.4f, out);
    shifting_ = in.shifting;

    // Nitro: Schleife solange er brennt (EAXTunerCar::UpdateNitrous 0x5278e0 startet und stoppt FX_NITROUS_01),
    // Platz 1 Schleife, 3 beim Zünden, 2 am Ende (Wahl der Einzeltöne ist Annahme).
    if (in.nitrous != nitrous_) shot({Bank::Nitrous, static_cast<uint8_t>(in.nitrous ? 3 : 2)}, 0.5f, out);
    nitrous_ = in.nitrous;
    loop(LoopChannel::Nitrous, {Bank::Nitrous, 1}, in.nitrous ? 0.4f : 0.0f, 1.0f, dt, out);

    tyres(in, dt, out);
    collisions(in, dt, out);

    road_.update(in, out);
    turbo_.update(in, dt, out);
    pops_.update(in, dt, out);
    street_.update(in, dt, out);
    suspension_.update(in, dt, out);
    objects_.update(in, dt, out);
    wind_.update(in, dt, out);
    tunnel_.update(in, dt, out);
    props_.update(in, dt, out);
    return out;
}

}  // namespace nfsu::audio
