#pragma once
// Welcher Ton wann: macht aus dem Zustand des Spielerautos und den Ereignissen der Simulation Befehle für den
// Mischer. Kein Gerät, keine Dateien, keine eigene Uhr (dt kommt vom Modus, core/frame_clock.h). Ausgeführt
// werden die Befehle von sfx_player.h.
//
// Belegt und angenommen steht je Ton in docs/module-audio.md "Fahr- und Menügeräusche". Kurz: die Bank je Ton,
// die Wahl nach Ausbaustufe, die Menütöne und die Verstärkung des Schlupfs stammen aus Speed.exe bzw. den
// Spieldaten; Lautstärkekurven, Schwellen und die Wahl einzelner Plätze sind eigene Annahmen.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu::audio {

// Welche Bank (Pfade in game_sounds.h, race_sound_paths).
enum class Bank : uint8_t { Common, Engine, Shift, Skid, Wind, Impact, Scrape, Nitrous };
constexpr int kBankCount = 8;
using BankPaths = std::array<std::string, kBankCount>;  // Index = Bank, leer = keine

struct SampleRef {
    Bank bank = Bank::Common;
    uint8_t slot = 1;  // Platz in der BNKl-Bank, ab 1
};

// Eine Schleife je Kanal.
enum class LoopChannel : uint8_t { Engine, SkidSide, SkidSpin, Wind, Scrape, Nitrous };
constexpr int kLoopChannels = 6;

enum class SoundOp : uint8_t {
    Shot,   // sample einmal abspielen
    Start,  // sample als Schleife auf channel
    Set,    // Lautstärke und Tonhöhe der Schleife auf channel
    Stop,   // Schleife auf channel beenden
};

struct SoundCommand {
    SoundOp op = SoundOp::Shot;
    LoopChannel channel = LoopChannel::Engine;  // nicht bei Shot
    SampleRef sample;                           // nur Shot und Start
    float volume = 0;
    float pitch = 1;
};

// Menütöne: PlayUISoundFX 0x51c770 mit FEScreenSound_MapEventDefault 0x4ccd20 spielt aus FE_COMMON die Probe
// 0 (hoch), 1 (runter), 2 (links), 3 (rechts), 4 (Auswahl), 5 (zurück), 10 (Meldungsfenster); Probe k liegt auf
// Platz k + 1 (Probenliste im Modul).
enum class MenuSound : uint8_t { Up, Down, Left, Right, Select, Back, Dialog, Refused };
SampleRef menu_sample(MenuSound sound);
SoundCommand menu_command(MenuSound sound);

struct WheelSound {
    bool grounded = false;
    int surface = 0;      // Belag; 8 und 9 sind Feldweg (Partikel XETT_DIRTRD_DR in der Belagtabelle 0x6ef2f0)
    float slip_long = 0;  // r * omega - v längs, m/s
    float slip_side = 0;  // Quergeschwindigkeit am Rad, m/s
};

// Stand eines Bilds. Die Ereignisfelder (countdown, go, Stöße) gelten genau für dieses Bild.
struct RaceSoundInput {
    float speed = 0;         // m/s
    float rpm_fraction = 0;  // 0 Leerlauf .. 1 Höchstdrehzahl
    float throttle = 0;      // 0..1
    std::array<WheelSound, 4> wheels{};
    bool shifting = false;
    bool nitrous = false;
    float wall_impact = 0;  // größter Stoß gegen eine Wand (Vehicle::resolve_contact), t*m/s
    bool wall_contact = false;
    float car_impact = 0;  // größter Stoß gegen ein Auto (Vehicle::collide)
    int countdown = 0;     // 3, 2, 1 in dem Bild, in dem die Zahl erscheint
    bool go = false;
    bool paused = false;
};

// Alle Proben, die RaceSounds verlangen kann. Die App lädt sie beim Rennstart, damit nicht der erste Stoß mitten
// im Rennen eine Bank von der Platte holt.
std::vector<SampleRef> race_samples();

class RaceSounds {
public:
    // Befehle dieses Bilds, in der Reihenfolge der Ausführung.
    std::vector<SoundCommand> update(const RaceSoundInput& in, float dt);

private:
    struct Loop {
        bool on = false;
        float volume = 0;
    };

    void loop(LoopChannel channel, SampleRef sample, float target, float pitch, float dt,
              std::vector<SoundCommand>& out);
    void shot(SampleRef sample, float volume, std::vector<SoundCommand>& out) const;
    void tyres(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void collisions(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);

    std::array<Loop, kLoopChannels> loops_{};
    bool first_ = true;
    bool shifting_ = false;
    bool nitrous_ = false;
    float side_for_ = 0;  // Sekunden Querschlupf am Stück
    float spin_for_ = 0;
    float wall_hold_ = 0;  // Rest, in dem die Wandberührung noch gilt
    float impact_cooldown_ = 0;
};

}  // namespace nfsu::audio
