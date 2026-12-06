#include "audio/scdl.h"

#include <stdexcept>

namespace nfsu::audio {

size_t decode_scdl(ByteView chunk, std::vector<EaXaDecoder>& decoders, std::vector<int16_t>& out) {
    const size_t channels = decoders.size();
    const size_t frames = chunk.read<uint32_t>(8) & 0x7fffffffu;
    // Mehr Proben, als die Bytes hergeben können (15 Byte je 28 Proben), ist ein kaputter Block.
    if (frames > (chunk.size / kEaXaFrameBytes + 1) * kEaXaFrameSamples)
        throw std::runtime_error("SCDl: Probenzahl passt nicht zur Blockgröße");
    out.resize(frames * channels);
    if (frames == 0) return 0;
    const size_t base = 0xc + 4 * channels;
    for (size_t k = 0; k < channels; ++k) {
        const size_t off = chunk.read<uint32_t>(0xc + 4 * k);
        decoders[k].decode(chunk, base + off, frames, out.data() + k, channels);
    }
    return frames;
}

}  // namespace nfsu::audio
