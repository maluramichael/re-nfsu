#include "audio/sfx_player.h"

#include <exception>
#include <stdexcept>

#include "core/log.h"

namespace nfsu::audio {
namespace {

SoundGroup group_of(Bank bank) {
    if (bank == Bank::Skid) return SoundGroup::Tire;
    return bank == Bank::Shift ? SoundGroup::Engine : SoundGroup::Effects;
}

SoundClass class_of(Bank bank) {
    switch (bank) {
        case Bank::Common:
        case Bank::FrontEnd:
            return SoundClass::Unmixed;
        case Bank::Shift:
            return SoundClass::Shifting;
        case Bank::Skid:
            return SoundClass::Tyres;
        case Bank::Wind:
            return SoundClass::Wind;
        case Bank::Impact:
        case Bank::Scrape:
            return SoundClass::Hits;
        case Bank::Nitrous:
            return SoundClass::Nitrous;
        case Bank::Road:
            return SoundClass::Road;
        case Bank::Turbo:
            return SoundClass::Turbo;
        case Bank::Exhaust:
            return SoundClass::Engine;
        case Bank::Street:
            return SoundClass::Surroundings;
    }
    return SoundClass::Unmixed;
}

}  // namespace

SfxPlayer::SfxPlayer(Mixer& mixer, BankPaths paths) : mixer_(mixer), paths_(std::move(paths)) {}

std::shared_ptr<const PcmSound> SfxPlayer::sample(SampleRef ref) {
    const size_t b = static_cast<size_t>(ref.bank);
    const int key = int(b) * 256 + ref.slot;
    const auto found = samples_.find(key);
    if (found != samples_.end()) return found->second;
    std::shared_ptr<const PcmSound> sound;
    if (!paths_[b].empty()) {
        try {
            if (!banks_[b]) banks_[b] = std::make_unique<SoundBank>(SoundBank::load(paths_[b]));
            const BankSample* s = banks_[b]->find_slot(ref.slot);
            if (!s) throw std::runtime_error("Platz " + std::to_string(ref.slot) + " fehlt in " + paths_[b]);
            sound = std::make_shared<PcmSound>(banks_[b]->decode(*s));
        } catch (const std::exception& e) {
            log_line("Ton: %s", e.what());
        }
    }
    samples_[key] = sound;
    return sound;
}

void SfxPlayer::execute(const SoundCommand& c) {
    std::shared_ptr<Voice>& loop = loops_[static_cast<size_t>(c.channel)];
    switch (c.op) {
        case SoundOp::Shot:
        case SoundOp::Once:
        case SoundOp::Start: {
            const std::shared_ptr<const PcmSound> sound = sample(c.sample);
            if (!sound) return;
            const bool looping = c.op == SoundOp::Start;
            const bool held = looping || c.op == SoundOp::Once;
            if (held && loop) loop->stop();
            std::shared_ptr<Voice> v =
                mixer_.play(std::make_unique<SampleSource>(sound, looping), c.volume, group_of(c.sample.bank),
                            c.sound_class.value_or(class_of(c.sample.bank)));
            v->set_pitch(c.pitch);
            v->set_pan(c.pan);
            if (held) loop = std::move(v);
            break;
        }
        case SoundOp::Set:
            if (!loop) return;
            loop->set_volume(c.volume);
            loop->set_pitch(c.pitch);
            loop->set_pan(c.pan);
            break;
        case SoundOp::Stop:
            if (loop) loop->stop();
            loop.reset();
            break;
    }
}

void SfxPlayer::execute(const std::vector<SoundCommand>& commands) {
    for (const SoundCommand& c : commands) execute(c);
}

void SfxPlayer::stop_loops() {
    for (std::shared_ptr<Voice>& v : loops_) {
        if (v) v->stop();
        v.reset();
    }
}

}  // namespace nfsu::audio
