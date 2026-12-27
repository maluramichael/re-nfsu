#include "fx/world_emitters.h"

#include <cstdint>

namespace nfsu::fx {
namespace {

constexpr uint32_t kEmitterChunk = 0x35020;
constexpr uint32_t kEmitterVersion = 5;
constexpr size_t kEmitterSize = 0xc0;

const ParticleEmitterDef* find_def(const std::vector<ParticleEmitterDef>& defs, uint32_t key) {
    for (const ParticleEmitterDef& d : defs)
        if (d.key == key) return &d;
    return nullptr;
}

Emitter read_emitter(const ByteView& r) {
    Emitter e;
    e.state = r.read<int32_t>(0x10);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) e.transform.m[i][j] = r.read<float>(0x30 + size_t(i * 16 + j * 4));
    e.velocity = {r.read<float>(0x70), r.read<float>(0x74), r.read<float>(0x78)};
    return e;
}

}  // namespace

WorldEmitters::WorldEmitters(const ChunkFile& track, const std::vector<ParticleEmitterDef>& global_defs,
                             ParticleSystem& system)
    : defs_(load_particle_defs(track)), system_(system) {
    const ByteView bytes = track.bytes();
    track.walk([&](const Chunk& c, int) {
        if (c.id != kEmitterChunk) return;
        const ByteView data = c.aligned_payload(bytes, 16);
        if (data.size < 0x10 || data.read<uint32_t>(8) != kEmitterVersion) return;
        const uint32_t count = data.read<uint32_t>(0xc);
        for (uint32_t k = 0; k < count && 0x10 + (size_t(k) + 1) * kEmitterSize <= data.size; ++k) {
            const ByteView record = data.sub(0x10 + size_t(k) * kEmitterSize, kEmitterSize);
            Emitter e = read_emitter(record);
            // The global definitions come first in the list of the game (0x402b40).
            const uint32_t key = record.read<uint32_t>(0x0c);
            e.def = find_def(global_defs, key);
            if (!e.def) e.def = find_def(defs_, key);
            if (e.def && (e.state == 0 || e.state == 1)) emitters_.push_back(e);
        }
    });
    for (Emitter& e : emitters_) start_phase(e);
}

void WorldEmitters::start_phase(Emitter& e) {
    const bool on = e.state == 1;
    const float duration = on ? e.def->on_time : e.def->off_time;
    const float span = duration * (on ? e.def->on_time_var : e.def->off_time_var);
    e.timer = duration == 0 ? 0 : duration - span + system_.draw(e) * span;
    e.accumulator = 0;
}

void WorldEmitters::update(float dt) {
    for (Emitter& e : emitters_) {
        if (e.state == 1) system_.emit(e, dt);
        if (e.timer == 0) continue;
        const float left = e.timer - dt;
        if (left > 0) {
            e.timer = left;
            continue;
        }
        e.state = e.state == 1 ? 0 : 1;
        start_phase(e);
        if (e.timer != 0) e.timer += left;
    }
}

}  // namespace nfsu::fx
