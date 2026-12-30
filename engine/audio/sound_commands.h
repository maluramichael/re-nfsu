#pragma once
// What the race sounds take and give: the state of a frame, and commands for SfxPlayer (sfx_player.h).
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "audio/sound_class.h"
#include "audio/tunnel.h"
#include "core/math.h"

namespace nfsu::audio {

// Welche Bank (Pfade in game_sounds.h, race_sound_paths).
enum class Bank : uint8_t {
    Common,
    Shift,
    Skid,
    Wind,
    Impact,
    Scrape,
    Nitrous,
    Road,
    Turbo,
    Exhaust,
    Street,
    FrontEnd
};
constexpr int kBankCount = 12;
using BankPaths = std::array<std::string, kBankCount>;  // Index = Bank, leer = keine

struct SampleRef {
    Bank bank = Bank::Common;
    uint8_t slot = 1;  // Platz in der BNKl-Bank, ab 1
};

// One voice per channel: a loop, or a sample that is steered while it plays (SoundOp::Once).
enum class LoopChannel : uint8_t {
    Skid1,  // left side, in the order of the bank's program
    Skid2,
    Skid3,
    Skid4,
    Skid5,
    Skid6,  // right side
    Skid7,
    Skid8,
    Skid9,
    Skid10,
    Wind1,  // two sides of three samples, in the order of the bank's program
    Wind2,
    Wind3,
    Wind4,
    Wind5,
    Wind6,
    Scrape1,
    Scrape2,
    Scrape3,
    Scrape4,
    Scrape5,
    Nitrous,
    Road1,  // two sides, each with three loops of three voices (road_noise.h)
    Road2,
    Road3,
    Road4,
    Road5,
    Road6,
    Road7,
    Road8,
    Road9,
    Road10,
    Road11,
    Road12,
    Road13,
    Road14,
    Road15,
    Road16,
    Road17,
    Road18,
    RoadEdge1,  // a transition per side
    RoadEdge2,
    Turbo,
    Horn,
    Landing,
    BottomOut,
    Tunnel,
    Lamp1,
    Lamp2,
    Pillar1,
    Pillar2,
    PropHit1,
    PropHit2,
    PropHit3,
    PropHit4,
    PropHit5,
    WorldHit1,
    WorldHit2,
    WorldHit3,
    WorldHit4,
    WorldHit5,
};
constexpr int kLoopChannels = 61;

enum class SoundOp : uint8_t {
    Shot,   // play sample once, without a channel
    Once,   // play sample once on channel
    Start,  // sample as a loop on channel
    Set,    // volume, pitch and side of what plays on channel
    Stop,   // end what plays on channel
};

struct SoundCommand {
    SoundOp op = SoundOp::Shot;
    LoopChannel channel = LoopChannel::Skid1;  // nicht bei Shot
    SampleRef sample;                          // only Shot, Once and Start
    float volume = 0;
    float pitch = 1;
    float pan = 0;                                         // -1 left .. 1 right
    std::optional<SoundClass> sound_class = std::nullopt;  // empty: the one of the bank
};

struct WheelSound {
    bool grounded = false;
    bool left = false;
    bool front = false;
    int surface = 0;        // Belag; 8 und 9 sind Feldweg (Partikel XETT_DIRTRD_DR in der Belagtabelle 0x6ef2f0)
    float slip_long = 0;    // m/s, r * omega - speed along the wheel; both 0 while the tyre does not slide
    float slip_side = 0;    // m/s, speed across the wheel
    float grip_use = 0;     // share of the grip in use, 0..1
    float compression = 0;  // of the spring, share of its way, 0..1
};

// A traffic car as the player hears it.
struct StreetCar {
    Vec3 position;
    Vec3 velocity;
    bool large = false;  // truck or bus: the low horn
};

// A car pushes against a street prop.
struct PropHitSound {
    int car = 0, prop = 0;    // together the contact: it sounds once
    uint32_t smack_type = 0;  // StreetPropClass::smack_type
    Vec3 position;
    float speed = 0;  // m/s the hit gives the prop, 0 while it holds
    bool by_player = false;
    float car_speed = 0;  // m/s
};

// Where a car is hit: its nose or tail, its side, or by the road on its roof or floor.
enum class HitPart : uint8_t { End, Side, Roof, Floor };

// A car pushes against a wall, the road or another car.
struct WorldHitSound {
    static constexpr int kWall = -1;

    int car = 0, other = kWall;  // together the contact: it sounds once
    Vec3 position;
    std::optional<uint32_t> road_polygon;  // the body on the road, other is kWall then
    Vec3 direction;                        // of the impulse, length 1. Not for two cars: tells one wall from the next
    float impulse = 0;                     // t*m/s
    float sliding = 0;                     // m/s along the surface
    HitPart part = HitPart::End;
    bool by_player = false;
};

// How a player's car is out of a drag race. Stays set once it is.
struct DragWreck {
    bool engine_blown = false;
    bool totaled = false;  // hit too hard, also after the engine has blown
};
constexpr size_t kSoundPlayers = 2;  // at this screen

// Stand eines Bilds. Die Ereignisfelder (countdown, go, Stöße) gelten genau für dieses Bild.
struct RaceSoundInput {
    float speed = 0;  // m/s
    std::array<WheelSound, 4> wheels{};
    bool shifting = false;
    bool nitrous = false;
    // Impulses of the bump stops since the start (Vehicle::bottom_out_total), and from which impulse per frame the
    // ground under the car is heard and when it is at its loudest.
    float bottom_out_total = 0;
    float bottom_out_from = 0, bottom_out_full = 0;
    int countdown = 0;  // 3, 2, 1 in dem Bild, in dem die Zahl erscheint
    bool go = false;
    bool paused = false;
    // Engine of the player's car.
    float rpm = 0;                // 0..10000, share of the highest engine speed
    float rpm_share = 0;          // 0 idle .. 1 highest engine speed
    float throttle = 0;           // 0..1
    float braking = 0;            // 0..1, foot brake or handbrake, whichever is pressed more
    float load = 0;               // 0..100, share of the largest torque
    int gear = 1;                 // as EngineDrive::gear: 1 neutral, 2 first gear
    double race_time = 0;         // s since GO, 0 before
    bool special_camera = false;  // the jump or crash camera shows the car
    // Where the player is and what drives around them.
    bool hood = false;  // hood camera
    Vec3 position, velocity, forward{1, 0, 0};
    Vec3 ear, look{1, 0, 0};  // camera and its direction
    TunnelPlace tunnel;
    std::vector<StreetCar> traffic;  // the same car keeps its place, one out of sight is far away
    std::vector<PropHitSound> prop_hits;
    std::vector<WorldHitSound> world_hits;
    std::optional<Vec3> train;  // the engine of the train, once it has started
    std::optional<Vec3> plane;  // the plane, also while it stands still. Empty where it is never heard
    std::array<DragWreck, kSoundPlayers> wrecks{};
};

}  // namespace nfsu::audio
