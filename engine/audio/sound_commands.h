#pragma once
// What the race sounds take and give: the state of a frame, and commands for SfxPlayer (sfx_player.h).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/math.h"

namespace nfsu::audio {

// Welche Bank (Pfade in game_sounds.h, race_sound_paths).
enum class Bank : uint8_t { Common, Shift, Skid, Wind, Impact, Scrape, Nitrous, Road, Turbo, Exhaust, Street };
constexpr int kBankCount = 11;
using BankPaths = std::array<std::string, kBankCount>;  // Index = Bank, leer = keine

struct SampleRef {
    Bank bank = Bank::Common;
    uint8_t slot = 1;  // Platz in der BNKl-Bank, ab 1
};

// Eine Schleife je Kanal.
enum class LoopChannel : uint8_t { SkidSide, SkidSpin, Wind, Scrape, Nitrous, RoadLeft, RoadRight, Turbo, Horn };
constexpr int kLoopChannels = 9;

enum class SoundOp : uint8_t {
    Shot,   // sample einmal abspielen
    Start,  // sample als Schleife auf channel
    Set,    // Lautstärke und Tonhöhe der Schleife auf channel
    Stop,   // Schleife auf channel beenden
};

struct SoundCommand {
    SoundOp op = SoundOp::Shot;
    LoopChannel channel = LoopChannel::SkidSide;  // nicht bei Shot
    SampleRef sample;                             // nur Shot und Start
    float volume = 0;
    float pitch = 1;
    float pan = 0;  // -1 left .. 1 right
};

struct WheelSound {
    bool grounded = false;
    bool left = false;
    bool front = false;
    int surface = 0;      // Belag; 8 und 9 sind Feldweg (Partikel XETT_DIRTRD_DR in der Belagtabelle 0x6ef2f0)
    float slip_long = 0;  // r * omega - v längs, m/s
    float slip_side = 0;  // Quergeschwindigkeit am Rad, m/s
};

// A traffic car as the player hears it.
struct StreetCar {
    Vec3 position;
    Vec3 velocity;
    bool large = false;  // truck or bus: the low horn
};

// Stand eines Bilds. Die Ereignisfelder (countdown, go, Stöße) gelten genau für dieses Bild.
struct RaceSoundInput {
    float speed = 0;  // m/s
    std::array<WheelSound, 4> wheels{};
    bool shifting = false;
    bool nitrous = false;
    float wall_impact = 0;  // größter Stoß gegen eine Wand (Vehicle::resolve_contact), t*m/s
    bool wall_contact = false;
    float car_impact = 0;  // größter Stoß gegen ein Auto (Vehicle::collide)
    int countdown = 0;     // 3, 2, 1 in dem Bild, in dem die Zahl erscheint
    bool go = false;
    bool paused = false;
    // Engine of the player's car.
    float rpm = 0;        // 0..10000, share of the highest engine speed
    float rpm_share = 0;  // 0 idle .. 1 highest engine speed
    float throttle = 0;   // 0..1
    float load = 0;       // 0..100, share of the largest torque
    // Where the player is and what drives around them.
    bool hood = false;  // hood camera
    Vec3 position, velocity, forward{1, 0, 0};
    Vec3 ear, look{1, 0, 0};         // camera and its direction
    std::vector<StreetCar> traffic;  // the same car keeps its place, one out of sight is far away
};

}  // namespace nfsu::audio
