#pragma once
// Smoke, steam, sparks, water and birds standing in the city, as Speed.exe: each TRACKB<id>.lzc holds its own
// definitions (0x35021) and placed emitters (0x35020, 0xc0 bytes each). Particle_Load 0x402820 binds every emitter to
// its definition by key and queues it (ParticleEmitter_Queue 0x402bd0); Particles_UpdateSystem 0x403a60 lets the
// ones in state 1 emit and switches them on and off. (The 90 emitters of Global/GLOBALB.BUN are in state 3, a test
// stand that never emits.)
#include <cstddef>
#include <vector>

#include "assets/chunk.h"
#include "fx/particle_defs.h"
#include "fx/particle_system.h"

namespace nfsu::fx {

class WorldEmitters {
public:
    // Reads definitions and emitters of one track file. An emitter may use a definition of global_defs, which must
    // live as long as this object, as must system (its particle groups point at the emitters).
    WorldEmitters(const ChunkFile& track, const std::vector<ParticleEmitterDef>& global_defs, ParticleSystem& system);
    WorldEmitters(const WorldEmitters&) = delete;
    WorldEmitters& operator=(const WorldEmitters&) = delete;
    WorldEmitters(WorldEmitters&&) = delete;
    WorldEmitters& operator=(WorldEmitters&&) = delete;
    ~WorldEmitters() = default;

    // One world step: emit, then run the on/off rhythm (0x403a60).
    void update(float dt);

    const std::vector<Emitter>& emitters() const { return emitters_; }

private:
    // Sets the duration of the on (state 1) or off (state 0) phase the emitter is in; 0 = it stays.
    void start_phase(Emitter& e);

    std::vector<ParticleEmitterDef> defs_;
    std::vector<Emitter> emitters_;
    ParticleSystem& system_;
};

}  // namespace nfsu::fx
