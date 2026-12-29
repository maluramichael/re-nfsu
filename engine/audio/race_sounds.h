#pragma once
// Welcher Ton wann: macht aus dem Zustand des Spielerautos und den Ereignissen der Simulation Befehle für den
// Mischer. Kein Gerät, keine Dateien, keine eigene Uhr (dt kommt vom Modus, core/frame_clock.h). Ausgeführt
// werden die Befehle von sfx_player.h. The engines of all cars have their own logic in engine_sound.h.
//
// Belegt und angenommen steht je Ton in docs/module-audio.md "Fahr- und Menügeräusche". Kurz: die Bank je Ton,
// die Wahl nach Ausbaustufe, die Menütöne und die Verstärkung des Schlupfs stammen aus Speed.exe bzw. den
// Spieldaten; Lautstärkekurven, Schwellen und die Wahl einzelner Plätze sind eigene Annahmen.
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/exhaust_pops.h"
#include "audio/passing_objects.h"
#include "audio/prop_hit_sounds.h"
#include "audio/road_noise.h"
#include "audio/scrape_sounds.h"
#include "audio/sound_commands.h"
#include "audio/sound_patch.h"
#include "audio/suspension_sounds.h"
#include "audio/traffic_sounds.h"
#include "audio/tunnel_rush.h"
#include "audio/turbo_sound.h"
#include "audio/tyre_sounds.h"
#include "audio/wind_noise.h"
#include "audio/world_hit_sounds.h"

namespace nfsu::audio {

// Menütöne: PlayUISoundFX 0x51c770 mit FEScreenSound_MapEventDefault 0x4ccd20 spielt aus FE_COMMON die Probe
// 0 (hoch), 1 (runter), 2 (links), 3 (rechts), 4 (Auswahl), 5 (zurück), 10 (Meldungsfenster); Probe k liegt auf
// Platz k + 1 (Probenliste im Modul).
enum class MenuSound : uint8_t { Up, Down, Left, Right, Select, Back, Dialog, Refused };
SampleRef menu_sample(MenuSound sound);
SoundCommand menu_command(MenuSound sound);

// Alle Proben, die RaceSounds verlangen kann. Die App lädt sie beim Rennstart, damit nicht der erste Stoß mitten
// im Rennen eine Bank von der Platte holt.
std::vector<SampleRef> race_samples(bool drift = false);

// What the sounds have to know about the player's car.
struct RaceSoundCar {
    int engine_level = 0;  // engine upgrade 0..3
    TurboSetup turbo;
    int nitrous_volume = 0x7fff;  // EngineSoundInfo::nitrous_volume
    int tyre_level = 0;           // tyre upgrade 0..3
    bool drift = false;           // drift race
};

// The programs of the banks that decide how a sound is mixed (load_race_sound_rules in game_sounds.h). Without its
// program a sound stays silent, only hits on street props have a stand-in (prop_hit_sounds.h).
struct RaceSoundRules {
    std::shared_ptr<const SoundPatch> wind;          // class FX_WIND
    std::shared_ptr<const SoundPatch> world_impact;  // class IMPACT_WORLD
    std::shared_ptr<const SoundPatch> street_props;  // class IMPACT_SMOKABLE
    std::shared_ptr<const SoundPatch> tyres;         // class FX_SKID
    std::shared_ptr<const SoundPatch> scrape;        // class SCRAPE_WORLD
    std::shared_ptr<const SoundPatch> turbo;         // class FX_TURBO_01
    RoadRules road;                                  // class FX_ROADNOISE
};

class RaceSounds {
public:
    // spheres: what the car passes on this track, in this direction.
    explicit RaceSounds(const RaceSoundCar& car = {}, uint32_t seed = 1, const std::vector<SoundSphere>& spheres = {},
                        const RaceSoundRules& rules = {});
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

    std::array<Loop, kLoopChannels> loops_{};
    bool first_ = true;
    bool shifting_ = false;
    bool nitrous_ = false;
    float nitrous_volume_ = 1;
    TyreSounds tyres_;
    RoadNoise road_;
    TurboSound turbo_;
    ExhaustPops pops_;
    TrafficSounds street_;
    SuspensionSounds suspension_;
    PassingObjects objects_;
    WindNoise wind_;
    TunnelRush tunnel_;
    PropHitSounds props_;
    WorldHitSounds hits_;
    ScrapeSounds scrape_;
};

}  // namespace nfsu::audio
