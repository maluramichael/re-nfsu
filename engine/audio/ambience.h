#pragma once
// The city around the track: a stereo background that belongs to the part of the city the player is in, and single
// noises that come from a place there. The parts are the polygons the track streams its sections by. Speed.exe 1.4
// 0x5387c0 and 0x538c50 (part), 0x5396a0 (stream), 0x53ac30 (crossfade), 0x53a160 (single noises); which part has which
// streams is data of Speed.exe (ambience_data.cpp). docs/module-audio.md "Ambience".
#include <array>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "assets/track_data.h"
#include "assets/track_stream.h"
#include "audio/mixer.h"
#include "audio/sound_commands.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

// A part of the city: 'A'.. and 1..9. Boundary polygon 203 is B3.
struct CityPart {
    char district = 0;
    int number = 0;
    bool operator<(const CityPart& o) const {
        return district != o.district ? district < o.district : number < o.number;
    }
    bool operator==(const CityPart& o) const { return district == o.district && number == o.number; }
};
CityPart city_part(int boundary_id);
enum class CityCover { Open, Tunnel };

struct AmbienceTable {
    using Row = std::array<int, 9>;  // group per part 1..9 of a district, -1 none
    struct Noise {                   // a group of single noises, one of four places
        std::array<int, 4> group{};
        std::array<Vec3, 4> place{};
    };
    std::vector<int> sizes, volumes;  // stereo streams per group, volume 0..0x7fff
    int noise_size = 0;               // single noises per group
    std::vector<int> noise_volumes;
    std::map<std::pair<int, char>, Row> rows;  // set of rows, district
    std::map<char, Row> tunnel;                // in a tunnel instead of the row, where it has a group
    std::map<int, int> sets;                   // track -> set, a track that is missing has set 1
    std::map<CityPart, Noise> noises;

    // Text form, one entry per line, see ambience_data.cpp. Throws std::runtime_error on a malformed line.
    static AmbienceTable parse(const std::string& text);

    int set_of(int track_id) const;
    // Stereo group, -1 none: what played before goes on.
    int group(int set, CityPart part, CityCover cover) const;
};
// The table of Speed.exe (ambience_data.cpp).
const AmbienceTable& original_ambience_table();

// Seconds of a change of the background; the faster the player, the shorter (0x53ad8d).
struct AmbienceFade {
    float rise = 0;  // the new one, and the old one at its end
    float hold = 0;  // the old one stays this long before
};
enum class AmbienceEdge { Part, Tunnel };  // what the player crossed: into another part, or into or out of a tunnel
AmbienceFade ambience_fade(float speed, AmbienceEdge edge);

// Where the parts and tunnels of a track are.
struct AmbienceTrack {
    int track_id = 0;
    std::vector<StreamBoundary> parts;
    std::vector<TrackZone> tunnels;
};
AmbienceTrack ambience_track(int track_id, const TrackStream& stream, const std::vector<TrackZone>& zones);

struct AmbienceBanks {
    std::shared_ptr<StreamBank> stereo, mono;
};

class Ambience {
public:
    // mixer has to outlive this.
    Ambience(Mixer& mixer, AmbienceBanks banks, const AmbienceTable& table, AmbienceTrack track, uint32_t seed);
    ~Ambience();
    Ambience(const Ambience&) = delete;
    Ambience& operator=(const Ambience&) = delete;
    Ambience(Ambience&&) = delete;
    Ambience& operator=(Ambience&&) = delete;

    void update(const RaceSoundInput& in, float dt);
    int group() const { return group_; }              // stereo group that plays, -1 none
    int noise_group() const { return noise_.group; }  // of the last single noise, -1 none
    CityPart part() const { return part_; }

private:
    struct Background {
        std::shared_ptr<Voice> voice;
        int group = -1;
        float level = 0;  // 0..1, the fade
        float age = 0;    // seconds
    };
    struct SingleNoise {
        std::shared_ptr<Voice> voice;
        int group = -1;
        Vec3 place;
    };
    void enter(CityPart part);
    void change(int group, float speed, AmbienceEdge edge);
    void start(Background& b, int group);
    void play_backgrounds(float dt);
    void play_noise(const RaceSoundInput& in);
    void mute();

    Mixer& mixer_;
    AmbienceBanks banks_;
    const AmbienceTable& table_;
    AmbienceTrack track_;
    int set_;
    SoundRandom random_;
    UnheardPicker streams_, noises_;
    CityPart part_;
    int group_ = -1;
    CityCover cover_ = CityCover::Open;
    Background now_, before_;
    AmbienceFade fade_;
    SingleNoise noise_;
};

}  // namespace nfsu::audio
