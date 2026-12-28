#include "audio/road_noise.h"

#include <algorithm>
#include <cmath>

#include "audio/hearing.h"

namespace nfsu::audio {
namespace {

constexpr float kFullVolume = 32767;
constexpr float kHoodShare = 8000 / 32768.f;  // the hood camera hears the road through the car (0x52a890)
constexpr float kGone = 0.5f;                 // m/s, own value: a car at rest makes no road noise

// Volume of each loop (0x6f4ea8).
constexpr std::array<float, 8> kLoopVolume{12000, 25000, 28000, 26000, 18500, 8000, 8000, 32500};
constexpr int kPaved = 5, kPavedRight = 6;  // both sides on the same asphalt: two different loops
constexpr int kFirstLoopSlot = 5;

// Transitions: index k is place k + 1 of the bank (0x52cf20, 0x52ae60).
constexpr int kOntoGrate = 0, kOffGrate = 1, kOntoRough = 2;
constexpr float kGrateVolume = 12000, kRoughVolume = 24500;

struct CurvePoint {
    float mph, volume;
};
constexpr std::array<CurvePoint, 5> kSpeedCurve{{{0, 0}, {60, 28000}, {100, 32500}, {150, 24500}, {175, 18000}}};

bool grate(int surface) {
    return surface == 11 || surface == 16;
}

// Surface under the wheels of one side: the first one on the ground, the front one before the rear one.
int side_surface(const RaceSoundInput& in, bool left) {
    int surface = -1;
    for (const WheelSound& w : in.wheels)
        if (w.grounded && w.left == left && (surface < 0 || w.front)) surface = w.surface;
    return surface;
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
    for (size_t k = 1; k < kSpeedCurve.size(); ++k) {
        const CurvePoint &a = kSpeedCurve[k - 1], &b = kSpeedCurve[k];
        if (mph <= b.mph)
            return (a.volume + (b.volume - a.volume) * (std::max)(0.0f, mph - a.mph) / (b.mph - a.mph)) / kFullVolume;
    }
    return kSpeedCurve.back().volume / kFullVolume;
}

int RoadNoise::transition(int from, int to) {
    if (from == to || from < 0) return -1;
    if (grate(to)) return kOntoGrate;
    if (to == 14) return kOntoRough + random_.below(2);
    return grate(from) ? kOffGrate : -1;
}

void RoadNoise::roll(Side& side, int index, const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    LoopTone tone;
    tone.pan = side.pan;
    if (index >= 0 && in.speed > kGone) {
        tone.sample = {Bank::Road, static_cast<uint8_t>(kFirstLoopSlot + index)};
        tone.volume = kLoopVolume[static_cast<size_t>(index)] / kFullVolume * road_noise_level(in.speed);
        if (in.hood) tone.volume *= kHoodShare;
    }
    side.loop.set(tone, out);
}

void RoadNoise::update(const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    std::array<int, 2> index{};
    for (size_t k = 0; k < sides_.size(); ++k) {
        Side& side = sides_[k];
        const int surface = side_surface(in, k == 0);
        index[k] = road_noise_index(surface);
        if (surface < 0) continue;  // in the air: silent, the surface before it stays known
        const int shot = transition(side.surface, surface);
        side.surface = surface;
        if (shot < 0) continue;
        const float volume = (shot >= kOntoRough ? kRoughVolume : kGrateVolume) / kFullVolume;
        out.push_back({SoundOp::Shot,
                       LoopChannel{},
                       {Bank::Road, static_cast<uint8_t>(shot + 1)},
                       volume * road_noise_level(in.speed),
                       1.0f,
                       side.pan,
                       SoundClass::RoadEdges});
    }
    if (index[0] == kPaved && index[1] == kPaved) index[1] = kPavedRight;
    for (size_t k = 0; k < sides_.size(); ++k) roll(sides_[k], index[k], in, out);
}

void RoadNoise::mute(std::vector<SoundCommand>& out) const {
    for (const Side& side : sides_) side.loop.mute(out);
}

}  // namespace nfsu::audio
