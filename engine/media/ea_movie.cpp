#include "media/ea_movie.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

#include "audio/ea_xa.h"
#include "audio/scdl.h"
#include "media/mad_decoder.h"

namespace nfsu::media {
namespace {

bool tag_is(const uint8_t* p, const char (&tag)[5]) {
    return std::memcmp(p, tag, 4) == 0;
}

}  // namespace

EaMovie::EaMovie(std::vector<uint8_t> file) : file_(std::move(file)) {
    const ByteView d(file_.data(), file_.size());
    bool have_header = false;
    for (size_t o = 0; o + 8 <= d.size;) {
        const uint32_t size = d.read<uint32_t>(o + 4);
        if (size < 8 || size > d.size - o) throw std::runtime_error("Film: Chunkgröße falsch bei " + std::to_string(o));
        const uint8_t* tag = d.data + o;
        if (tag_is(tag, "MADk") || tag_is(tag, "MADm") || tag_is(tag, "MADe")) {
            if (frames_.empty()) {
                const MadHeader h = read_mad_header(d.sub(o, size));
                width_ = h.width;
                height_ = h.height;
                frame_ms_ = h.frame_ms;
            }
            frames_.push_back({o, size});
        } else if (tag_is(tag, "SCHl")) {
            sound_ = audio::parse_pt_header(d.sub(0, o + size), o + 8);
            if (sound_.codec != static_cast<uint8_t>(audio::Codec::EaXa) || sound_.channels > 2)
                throw std::runtime_error("Film: Ton mit Codec " + std::to_string(sound_.codec) + " und " +
                                         std::to_string(sound_.channels) + " Kanälen wird nicht unterstützt");
            have_header = true;
        } else if (tag_is(tag, "SCDl")) {
            if (!have_header) throw std::runtime_error("Film: Tonblock vor dem Tonkopf");
            const uint32_t samples = d.read<uint32_t>(o + 8) & 0x7fffffffu;
            if (samples > size * 2) throw std::runtime_error("Film: Probenzahl eines Tonblocks zu groß");
            audio_samples_ += samples;
            blocks_.push_back({o, size});
        }
        o += size;
    }
    if (frames_.empty() || frame_ms_ == 0) throw std::runtime_error("Film ohne MAD-Bilder");
}

ByteView EaMovie::video_chunk(size_t index) const {
    const Span& s = frames_.at(index);
    return {file_.data() + s.offset, s.size};
}

ByteView EaMovie::audio_block(size_t index) const {
    const Span& s = blocks_.at(index);
    return {file_.data() + s.offset, s.size};
}

audio::PcmSound EaMovie::decode_audio() const {
    audio::PcmSound sound;
    sound.rate = sound_.rate;
    sound.channels = sound_.channels;
    sound.samples.reserve(size_t(audio_samples_) * sound_.channels);
    std::vector<audio::EaXaDecoder> decoders(sound_.channels);
    std::vector<int16_t> block;
    for (size_t i = 0; i < blocks_.size(); ++i) {
        audio::decode_scdl(audio_block(i), decoders, block);
        sound.samples.insert(sound.samples.end(), block.begin(), block.end());
    }
    return sound;
}

double EaMovie::duration() const {
    const double video = double(frames_.size()) * frame_seconds();
    const double sound = has_audio() ? double(audio_samples_) / sound_.rate : 0.0;
    return (std::max)(video, sound);
}

}  // namespace nfsu::media
