#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace nfsu::audio {
namespace {
constexpr size_t kInputFrames = 1024;  // Eingabeblock je Stimme

struct StereoGain {
    float left, right;
};

StereoGain pan_gain(float pan, int channels) {
    constexpr float kQuarterPi = 0.785398163f;
    pan = std::clamp(pan, -1.0f, 1.0f);
    if (channels == 1) return {std::cos((pan + 1) * kQuarterPi), std::sin((pan + 1) * kQuarterPi)};
    return {pan > 0 ? 1 - pan : 1.0f, pan < 0 ? 1 + pan : 1.0f};
}
}  // namespace

// --- SampleSource ----------------------------------------------------------------------------

SampleSource::SampleSource(std::shared_ptr<const PcmSound> sound, bool loop) : sound_(std::move(sound)), loop_(loop) {
    if (!sound_ || sound_->channels < 1) throw std::invalid_argument("SampleSource: leere Probe");
    loop_end_ = sound_->frames();
    if (sound_->looped) {
        loop_start_ = sound_->loop_start;
        loop_end_ = std::min<size_t>(size_t(sound_->loop_end) + 1, sound_->frames());  // Tag 0x87 ist einschließlich
    }
}

size_t SampleSource::pull(int16_t* out, size_t frames) {
    const int ch = sound_->channels;
    size_t done = 0;
    while (done < frames) {
        const size_t end = loop_ ? loop_end_ : sound_->frames();
        if (pos_ >= end) {
            if (!loop_ || loop_end_ <= loop_start_) break;
            pos_ = loop_start_;
        }
        const size_t n = std::min(frames - done, end - pos_);
        std::memcpy(out + done * ch, sound_->samples.data() + pos_ * ch, n * ch * sizeof(int16_t));
        pos_ += n;
        done += n;
    }
    return done;
}

// --- StreamSource ----------------------------------------------------------------------------

StreamSource::StreamSource(std::shared_ptr<StreamBank> bank, size_t stream_index, bool loop)
    : bank_(std::move(bank)), decoder_(bank_->data(), bank_->stream(stream_index)), loop_(loop) {}

size_t StreamSource::pull(int16_t* out, size_t frames) {
    size_t n = decoder_.read(out, frames);
    if (n == 0 && loop_ && decoder_.length() > 0) {
        decoder_.rewind();
        n = decoder_.read(out, frames);
    }
    return n;
}

// --- Voice -----------------------------------------------------------------------------------

Voice::Voice(std::unique_ptr<PcmSource> source, SoundGroup group, SoundClass sound_class)
    : source_(std::move(source)), group_(group), class_(sound_class) {
    if (!source_) throw std::invalid_argument("Voice ohne Quelle");
    if (source_->channels() < 1 || source_->channels() > 2)
        throw std::runtime_error("Stimme: nur ein oder zwei Kanäle, Quelle hat " + std::to_string(source_->channels()));
    if (source_->rate() == 0) throw std::runtime_error("Stimme: Abtastrate 0");
    input_.resize(kInputFrames * source_->channels());
}

bool Voice::next_input(float (&frame)[2]) {
    if (input_pos_ == input_len_) {
        input_len_ = source_->pull(input_.data(), kInputFrames);
        input_pos_ = 0;
        if (input_len_ == 0) return false;
    }
    if (source_->channels() == 1) {
        frame[0] = frame[1] = input_[input_pos_];
    } else {
        frame[0] = input_[input_pos_ * 2];
        frame[1] = input_[input_pos_ * 2 + 1];
    }
    ++input_pos_;
    ++consumed_;
    return true;
}

void Voice::mix_into(float* out, size_t frames, uint32_t out_rate, MixGain gain) {
    if (finished_) return;
    if (stop_) {
        finished_ = true;
        return;
    }
    if (!primed_) {
        if (!next_input(cur_)) {
            finished_ = true;
            return;
        }
        prev_[0] = prev_[1] = 0;  // weicher Einsatz aus der Stille
        primed_ = true;
    }
    const float volume = volume_ * gain.voice;
    const StereoGain side = pan_gain(pan_, source_->channels());
    const float gain_l = volume * side.left;
    const float gain_r = volume * side.right;
    const double step = double(source_->rate()) * std::max(0.01f, float(pitch_)) / out_rate;

    float loudest = peak_ * 32768.0f;
    // Lineare Interpolation zwischen der vorigen und der aktuellen Eingabeprobe.
    for (size_t i = 0; i < frames; ++i) {
        const float f = static_cast<float>(frac_);
        const float l = (prev_[0] + (cur_[0] - prev_[0]) * f) * gain_l;
        const float r = (prev_[1] + (cur_[1] - prev_[1]) * f) * gain_r;
        out[2 * i] += l;
        out[2 * i + 1] += r;
        loudest = std::max(loudest, std::max(std::fabs(l), std::fabs(r)) * gain.master);
        frac_ += step;
        while (frac_ >= 1.0) {
            frac_ -= 1.0;
            prev_[0] = cur_[0];
            prev_[1] = cur_[1];
            if (source_ended_) {
                peak_ = loudest / 32768.0f;
                finished_ = true;
                return;
            }
            if (!next_input(cur_)) {
                source_ended_ = true;  // noch bis zur Stille ausklingen lassen
                cur_[0] = cur_[1] = 0;
            }
        }
    }
    peak_ = loudest / 32768.0f;
}

// --- Mixer -----------------------------------------------------------------------------------

Mixer::Mixer(uint32_t rate) : rate_(rate) {
    if (rate == 0) throw std::invalid_argument("Mixer: Rate 0");
    for (std::atomic<float>& g : groups_) g = 1.0f;
    reset_class_levels();
}

void Mixer::reset_class_levels() {
    for (std::atomic<float>& c : classes_) c = 1.0f;
}

std::shared_ptr<Voice> Mixer::play(std::unique_ptr<PcmSource> source, float volume, SoundGroup group,
                                   SoundClass sound_class) {
    auto v = std::make_shared<Voice>(std::move(source), group, sound_class);
    v->set_volume(volume);
    ScopedLock lock(lock_);
    voices_.push_back(v);
    return v;
}

void Mixer::stop_all() {
    ScopedLock lock(lock_);
    for (auto& v : voices_) v->stop();
}

size_t Mixer::voice_count() {
    ScopedLock lock(lock_);
    return voices_.size();
}

void Mixer::render(int16_t* out, size_t frames) {
    ScopedLock lock(lock_);
    mix_.assign(frames * 2, 0.0f);
    const float master = master_;
    for (auto& v : voices_) {
        const float level = classes_[static_cast<int>(v->sound_class())];
        v->mix_into(mix_.data(), frames, rate_, {group_volume(v->group()) * level, master});
    }
    voices_.erase(
        std::remove_if(voices_.begin(), voices_.end(), [](const std::shared_ptr<Voice>& v) { return v->finished(); }),
        voices_.end());
    uint64_t clipped = 0;
    for (size_t i = 0; i < frames * 2; ++i) {
        const float s = mix_[i] * master;
        if (s > 32767.0f) {
            out[i] = 32767;
            ++clipped;
        } else if (s < -32768.0f) {
            out[i] = -32768;
            ++clipped;
        } else {
            out[i] = static_cast<int16_t>(s);
        }
    }
    clipped_ += clipped;
}

}  // namespace nfsu::audio
