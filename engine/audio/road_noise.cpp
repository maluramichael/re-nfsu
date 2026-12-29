#include "audio/road_noise.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>

#include "audio/hearing.h"
#include "audio/voice_tone.h"

namespace nfsu::audio {
namespace {

constexpr float kFullVolume = 32767;
constexpr float kHoodShare = 8000 / 32768.f;  // the hood camera hears the road through the car (0x52ab3d)
constexpr int kHighestPitch = 0x1fff;         // of the parameter (0x52ab89)

// Volume of each loop (0x6f4ea8).
constexpr std::array<float, 8> kLoopVolume{12000, 25000, 28000, 26000, 18500, 8000, 8000, 32500};
constexpr int kPaved = 5, kPavedOther = 6;  // the second side to come onto the same asphalt takes another loop

// Transitions: index k is place k + 1 of the bank (0x52cf20, 0x52ae60).
constexpr int kOntoGrate = 0, kOffGrate = 1, kOntoRough = 2;
constexpr float kGrateVolume = 12000, kRoughVolume = 24500;
// How far a running transition is heard. The loops do not get quieter with the distance.
constexpr SoundReaches kEdgeReaches{{20, 90}, {20, 80}, {20, 60}};  // m, 0x6f4490

struct CurvePoint {
    float mph, value;
};
constexpr std::array<CurvePoint, 5> kSpeedCurve{{{0, 0}, {60, 28000}, {100, 32500}, {150, 24500}, {175, 18000}}};
constexpr CurvePoint kPitchAtRest{0, 1500}, kPitchFast{100, 4500};                     // 0x705848
constexpr CurvePoint kEdgeQuiet{12, 20000 / 32768.f}, kEdgeLoud{60, 32767 / 32768.f};  // 0x70589c
constexpr CurvePoint kEdgeLow{12, 3600}, kEdgeHigh{60, 4400};                          // 0x7058b8

// What slip and grip in use add at most, as a share. Per m/s of slip it is 0.01 (0x6b6490 to 0x6b64ac).
constexpr float kSlipGain = 0.01f;
struct Extra {
    float slip, grip;
};
constexpr Extra kMoreVolume{0.15f, 0.1f}, kMorePitch{0.2f, 0.15f};
constexpr float kMostVolume = 32000, kMostPitch = 6000;  // 0x6ccc78, 0x6ccbfc

float ramp(const CurvePoint& a, const CurvePoint& b, float mph) {
    return a.value + (b.value - a.value) * std::clamp((mph - a.mph) / (b.mph - a.mph), 0.0f, 1.0f);
}

bool grate(int surface) {
    return surface == 11 || surface == 16;
}

bool dirt(int surface) {
    return surface == 8 || surface == 9;
}

float with_extra(float value, const Extra& extra, float slip, float grip) {
    return value * (1 + (std::min)(kSlipGain * slip, extra.slip)) * (1 + extra.grip * (std::min)(grip, 1.0f));
}

}  // namespace

int road_noise_index(int surface) {
    switch (surface) {
        case 1:
        case 3:
            return 5;
        case 2:
        case 13:
            return 4;
        case 7:
        case 25:
        case 26:
            return 7;
        case 8:
        case 10:
        case 15:
            return 0;
        case 11:
        case 12:
            return 2;
        case 14:
            return 3;
        case 16:
            return 1;
        default:
            return -1;
    }
}

float road_noise_level(float speed) {
    const float mph = speed * kMphPerMs;
    for (size_t k = 1; k < kSpeedCurve.size(); ++k)
        if (mph <= kSpeedCurve[k].mph) return ramp(kSpeedCurve[k - 1], kSpeedCurve[k], mph) / kFullVolume;
    return kSpeedCurve.back().value / kFullVolume;
}

RoadNoise::RoadNoise(RoadRules rules, uint32_t seed) : rules_(std::move(rules)), random_(seed) {
    int channel = static_cast<int>(LoopChannel::Road1);
    for (Side& side : sides_)
        for (Roll& roll : side.rolls)
            for (size_t k = 0; k < kVoices; ++k) roll.voices.emplace_back(static_cast<LoopChannel>(channel++));
}

int RoadNoise::transition(int from, int to) {
    if (from == to || from < 0) return -1;
    if (grate(from)) return kOffGrate;  // also onto another rough surface (0x52a9c8)
    if (grate(to)) return kOntoGrate;
    return to == 14 ? kOntoRough + random_.below(2) : -1;
}

// A transition. It keeps the pitch and direction it began with (0x52a890 only sets its volume anew).
LoopTone RoadNoise::transition_tone(int index, float speed, int azimuth) const {
    if (!rules_.single) return {};
    const float mph = speed * kMphPerMs;
    const float volume = index >= kOntoRough ? kRoughVolume : kGrateVolume;
    PatchState state(rules_.single);
    state.set(RoadParam::Sample, index);
    state.set(RoadParam::Volume, static_cast<int>(volume * ramp(kEdgeQuiet, kEdgeLoud, mph)));
    state.set(RoadParam::Pitch, static_cast<int>(ramp(kEdgeLow, kEdgeHigh, mph)));
    state.set(RoadParam::Azimuth, azimuth);
    state.set(RoadParam::Mode, 1);
    state.tick(kPatchTickMs);  // nothing in this program changes later
    LoopTone tone = voice_tone(state.voices().front(), Bank::Road);
    tone.sound_class = SoundClass::RoadEdges;
    return tone;
}

// The loop so far fades out, the one of the new surface begins.
void RoadNoise::change_surface(Side& side, int surface) {
    const Side& other = sides_[side.left ? 1 : 0];
    side.surface = surface;
    side.index = road_noise_index(surface);
    if (side.index == kPaved && other.index == kPaved) side.index = kPavedOther;

    std::optional<PatchState>& so_far = side.rolls[side.current].state;
    if (so_far) so_far->release();
    side.current = (side.current + 1) % side.rolls.size();  // the oldest one makes room
    std::optional<PatchState>& state = side.rolls[side.current].state;
    state.reset();
    if (side.index < 0 || !rules_.loops) return;
    // Small seeds would all draw the same first stone.
    state.emplace(rules_.loops, static_cast<uint32_t>(random_.below(INT_MAX)));
    state->set(RoadParam::Sample, side.index);
    state->set(RoadParam::Dirt, dirt(surface) ? 1 : 0);
}

void RoadNoise::steer(Side& side, const SideWheels& wheels, const RaceSoundInput& in, int azimuth) {
    std::optional<PatchState>& state = side.rolls[side.current].state;
    if (!state) return;
    const float slip = std::hypot(wheels.slip_long, wheels.slip_side);
    // The right side is as loud as with all its grip in use: the original leaves the grip out there (0x52d956).
    const float grip = side.left ? wheels.grip_mean : 1.0f;
    float volume =
        (std::min)(kMostVolume, with_extra(road_noise_level(in.speed) * kFullVolume, kMoreVolume, slip, grip));
    volume *= kLoopVolume[static_cast<size_t>(side.index)] / 32768;
    if (in.hood) volume *= kHoodShare;
    const float rolling = ramp(kPitchAtRest, kPitchFast, in.speed * kMphPerMs);
    const float pitch = (std::min)(kMostPitch, with_extra(rolling, kMorePitch, slip, wheels.grip_mean));
    state->set(RoadParam::Volume, wheels.grounded ? static_cast<int>(volume) : 0);
    state->set(RoadParam::Pitch, (std::min)(static_cast<int>(pitch), kHighestPitch));
    state->set(RoadParam::Azimuth, azimuth);
}

void RoadNoise::play(Roll& roll, float dt, std::vector<SoundCommand>& out) {
    if (roll.state) roll.state->advance(dt);
    if (roll.state && roll.state->ended()) roll.state.reset();
    for (size_t k = 0; k < roll.voices.size(); ++k) {
        const bool sounds = roll.state && k < roll.state->voices().size();
        roll.voices[k].set(sounds ? voice_tone(roll.state->voices()[k], Bank::Road) : LoopTone{}, out);
    }
}

void RoadNoise::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    for (Side& side : sides_) {
        const SideWheels wheels(in, side.left);
        const int azimuth = patch_azimuth(heard_angle(in.ear, in.look, side_place(in, side.left)));
        const int before = side.surface, surface = wheels.surface_after(before);
        if (surface != before) {
            const int shot = transition(before, surface);
            if (shot >= 0 && wheels.grounded) {
                side.edge_tone = transition_tone(shot, in.speed, azimuth);
                side.edge.play(side.edge_tone, out);
            }
            change_surface(side, surface);
        }
        const float heard = heard_from(kEdgeReaches, in.ear, in.look, side_place(in, side.left)).volume;
        side.edge.set(side.edge_tone.volume * heard, side.edge_tone.pan, dt, out);
        steer(side, wheels, in, azimuth);
        for (Roll& roll : side.rolls) play(roll, dt, out);
    }
}

void RoadNoise::mute(std::vector<SoundCommand>& out) const {
    for (const Side& side : sides_) {
        for (const Roll& roll : side.rolls)
            for (const SoundLoop& voice : roll.voices) voice.mute(out);
        side.edge.mute(out);
    }
}

}  // namespace nfsu::audio
