#include "audio/ambience.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>
#include <stdexcept>

#include "audio/engine_sound.h"
#include "audio/hearing.h"

namespace nfsu::audio {
namespace {

constexpr int kPartsPerDistrict = 100;
constexpr int kDragSets = 19;  // from this set on: drag tracks, without single noises (0x53a1cb)
constexpr float kFullVolume = 32767;
constexpr float kPi = 3.14159265f;

// Change of the background (0x53ac30, constants 0x6b6378 to 0x6b6388).
constexpr float kFullSpeed = 200;  // m/s
constexpr float kRise = 0.25f, kRiseSlow = 1.25f;
constexpr float kHold = 2, kHoldSlow = 7;
constexpr float kTunnelRise = 0.25f, kTunnelHold = 4;
constexpr float kMinAge = 1;  // s, no change of a background younger than this (0x53ad2c)

template <size_t N>
bool read(std::istringstream& in, std::array<int, N>& out) {
    for (int& v : out) in >> v;
    return !in.fail();
}

std::vector<int> read_all(std::istringstream& in) {
    std::vector<int> out;
    for (int n = 0; in >> n;) out.push_back(n);
    if (in.eof()) in.clear();
    return out;
}

bool parse_noise(std::istringstream& in, AmbienceTable& table) {
    CityPart part;
    AmbienceTable::Noise noise;
    in >> part.district >> part.number;
    if (!read(in, noise.group)) return false;
    for (Vec3& p : noise.place) in >> p.x >> p.y >> p.z;
    table.noises[part] = noise;
    return !in.fail();
}

bool parse_row(std::istringstream& in, const std::string& kind, AmbienceTable& table) {
    int set = 0;
    char district = 0;
    AmbienceTable::Row row{};
    if (kind == "row") in >> set;
    in >> district;
    if (!read(in, row)) return false;
    if (kind == "row")
        table.rows[{set, district}] = row;
    else
        table.tunnel[district] = row;
    return true;
}

bool parse_entry(std::istringstream& in, const std::string& kind, AmbienceTable& table) {
    if (kind == "row" || kind == "tunnel") return parse_row(in, kind, table);
    if (kind == "noise") return parse_noise(in, table);
    if (kind == "track") {
        int track = 0;
        in >> track >> table.sets[track];
    } else if (kind == "noise_size") {
        in >> table.noise_size;
    } else if (kind == "sizes") {
        table.sizes = read_all(in);
    } else if (kind == "volumes") {
        table.volumes = read_all(in);
    } else if (kind == "noise_volumes") {
        table.noise_volumes = read_all(in);
    } else {
        return false;
    }
    return !in.fail();
}

float distance(const Vec3& a, const Vec3& b) {
    const Vec3 d = a - b;
    return std::sqrt(dot(d, d));
}

}  // namespace

CityPart city_part(int boundary_id) {
    return {static_cast<char>('@' + boundary_id / kPartsPerDistrict), boundary_id % kPartsPerDistrict};
}

AmbienceTable AmbienceTable::parse(const std::string& text) {
    AmbienceTable table;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream in(line);
        std::string kind;
        if (!(in >> kind) || kind[0] == '#') continue;
        if (!parse_entry(in, kind, table)) throw std::runtime_error("ambience table: cannot read line '" + line + "'");
    }
    return table;
}

int AmbienceTable::set_of(int track_id) const {
    const auto found = sets.find(track_id);
    return found == sets.end() ? 1 : found->second;
}

int AmbienceTable::group(int set, CityPart part, CityCover cover) const {
    if (part.number < 1 || part.number > 9) return -1;
    const auto k = static_cast<size_t>(part.number - 1);
    const auto below = tunnel.find(part.district);
    if (cover == CityCover::Tunnel && below != tunnel.end() && below->second[k] >= 0) return below->second[k];
    const auto row = rows.find({set, part.district});
    return row == rows.end() ? -1 : row->second[k];
}

AmbienceFade ambience_fade(float speed, AmbienceEdge edge) {
    if (edge == AmbienceEdge::Tunnel) return {kTunnelRise, kTunnelHold};
    const float slow = 1 - std::clamp(speed / kFullSpeed, 0.0f, 1.0f);
    return {kRise + kRiseSlow * slow, kHold + kHoldSlow * slow};
}

AmbienceTrack ambience_track(int track_id, const TrackStream& stream, const std::vector<TrackZone>& zones) {
    AmbienceTrack out{track_id, stream.boundaries, {}};
    for (const TrackZone& z : zones)
        if (z.type == ZoneTunnel) out.tunnels.push_back(z);
    return out;
}

Ambience::Ambience(Mixer& mixer, AmbienceBanks banks, const AmbienceTable& table, AmbienceTrack track, uint32_t seed)
    : mixer_(mixer),
      banks_(std::move(banks)),
      table_(table),
      track_(std::move(track)),
      set_(table.set_of(track_.track_id)),
      random_(seed),
      streams_(seed + 1),
      noises_(seed + 2) {}

Ambience::~Ambience() {
    for (const std::shared_ptr<Voice>& v : {now_.voice, before_.voice, noise_.voice})
        if (v) v->stop();
}

void Ambience::enter(CityPart part) {
    part_ = part;
    const auto found = table_.noises.find(part);
    if (found == table_.noises.end() || set_ >= kDragSets || !banks_.mono) return;
    if (noise_.voice && !noise_.voice->finished()) return;
    const auto k = static_cast<size_t>(random_.below(4));
    noise_.group = found->second.group[k];
    noise_.place = found->second.place[k];
    const int stream = noise_.group * table_.noise_size + noises_.pick(noise_.group, table_.noise_size);
    noise_.voice = mixer_.play(std::make_unique<StreamSource>(banks_.mono, static_cast<size_t>(stream), false), 0.0f,
                               SoundGroup::Effects, SoundClass::CityNoise);
}

void Ambience::start(Background& b, int group) {
    const auto g = static_cast<size_t>(group);
    const int first = std::accumulate(table_.sizes.begin(), table_.sizes.begin() + group, 0);
    const int stream = first + streams_.pick(group, table_.sizes[g]);
    b.voice = mixer_.play(std::make_unique<StreamSource>(banks_.stereo, static_cast<size_t>(stream), false), 0.0f,
                          SoundGroup::Effects, SoundClass::City);
    b.group = group;
}

void Ambience::change(int group, float speed, AmbienceEdge edge) {
    if (group < 0 || group == group_ || !banks_.stereo) return;
    if (now_.voice && now_.age < kMinAge) return;
    if (before_.voice) before_.voice->stop();
    before_ = std::move(now_);
    before_.age = 0;
    now_ = {};
    group_ = group;
    fade_ = ambience_fade(speed, edge);
    start(now_, group);
}

void Ambience::play_backgrounds(float dt) {
    const auto set_volume = [this](const Background& b) {
        // Along a quarter of a circle, so that two backgrounds together stay equally loud.
        const float share = static_cast<float>(table_.volumes[static_cast<size_t>(b.group)]) / kFullVolume;
        b.voice->set_volume(share * std::sin(b.level * kPi / 2));
    };
    if (now_.voice) {
        now_.age += dt;
        now_.level = (std::min)(1.0f, now_.level + dt / fade_.rise);
        if (now_.voice->finished()) start(now_, now_.group);
        set_volume(now_);
    }
    if (!before_.voice) return;
    before_.age += dt;
    if (before_.age > fade_.hold) before_.level -= dt / fade_.rise;
    if (before_.level <= 0 || before_.voice->finished()) {
        before_.voice->stop();
        before_ = {};
        return;
    }
    set_volume(before_);
}

void Ambience::play_noise(const RaceSoundInput& in) {
    if (!noise_.voice) return;
    const float angle = heard_angle(in.ear, in.look, noise_.place);
    const float share = static_cast<float>(table_.noise_volumes[static_cast<size_t>(noise_.group)]) / kFullVolume;
    noise_.voice->set_volume(share * engine_distance_volume(distance(noise_.place, in.ear), angle));
    noise_.voice->set_pan(-std::sin(angle));
}

void Ambience::mute() {
    for (const std::shared_ptr<Voice>& v : {now_.voice, before_.voice, noise_.voice})
        if (v) v->set_volume(0);
}

void Ambience::update(const RaceSoundInput& in, float dt) {
    if (in.paused) {
        mute();
        return;
    }
    const auto here = std::find_if(track_.parts.begin(), track_.parts.end(),
                                   [&](const StreamBoundary& b) { return b.contains(in.position.x, in.position.y); });
    if (here != track_.parts.end()) {
        const CityPart part = city_part(here->id);
        if (!(part == part_)) enter(part);
        const bool tunnel = std::any_of(track_.tunnels.begin(), track_.tunnels.end(),
                                        [&](const TrackZone& z) { return z.contains(in.position.x, in.position.y); });
        const CityCover cover = tunnel ? CityCover::Tunnel : CityCover::Open;
        change(table_.group(set_, part, cover), in.speed, cover == cover_ ? AmbienceEdge::Part : AmbienceEdge::Tunnel);
        cover_ = cover;
    }
    play_backgrounds(dt);
    play_noise(in);
}

}  // namespace nfsu::audio
