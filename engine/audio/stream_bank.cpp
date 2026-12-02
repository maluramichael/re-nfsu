#include "audio/stream_bank.h"

#include <cstring>
#include <stdexcept>

namespace nfsu::audio {
namespace {

bool tag_is(ByteView v, size_t offset, const char (&tag)[5]) {
    return std::memcmp(v.sub(offset, 4).data, tag, 4) == 0;
}

std::string at(const std::string& path, size_t offset) {
    return path + " bei " + std::to_string(offset);
}

}  // namespace

StreamBank::StreamBank(const std::string& path) : file_(path) {}

bool StreamBank::index_next() {
    if (scan_done_) return false;
    const ByteView d = file_.view();
    // Zwischen den Strömen steht nur Nullfüllung (ast.py check).
    size_t o = scan_pos_;
    while (o < d.size && d.data[o] == 0) ++o;
    padding_ += o - scan_pos_;
    if (o >= d.size) {
        scan_pos_ = o;
        scan_done_ = true;
        return false;
    }
    if (o + 8 > d.size || !tag_is(d, o, "SCHl")) throw std::runtime_error("Strombank: kein SCHl, " + at(path(), o));

    StreamInfo s;
    s.offset = o;
    const uint32_t head_size = d.read<uint32_t>(o + 4);
    if (head_size < 12 || head_size > d.size - o) throw std::runtime_error("Strombank: SCHl-Größe falsch, " + at(path(), o));
    // Der Kopf darf nicht über sein SCHl hinaus gelesen werden.
    s.header = parse_pt_header(d.sub(0, o + head_size), o + 8);
    s.first_chunk = o + head_size;

    size_t c = s.first_chunk;
    for (;;) {
        if (c + 8 > d.size) throw std::runtime_error("Strombank: Strom ohne SCEl, " + at(path(), s.offset));
        const uint32_t size = d.read<uint32_t>(c + 4);
        if (size < 8 || size > d.size - c) throw std::runtime_error("Strombank: Chunkgröße falsch, " + at(path(), c));
        if (tag_is(d, c, "SCDl")) {
            ++s.block_count;
            s.block_samples += d.read<uint32_t>(c + 8) & 0x7fffffffu;  // Maske wie 0x6505f0
        } else if (tag_is(d, c, "SCCl")) {
            s.scc_value = d.read<uint32_t>(c + 8);
        } else if (!tag_is(d, c, "SCEl")) {
            throw std::runtime_error("Strombank: unbekannter Chunk, " + at(path(), c));
        }
        c += size;
        if (tag_is(d, c - size, "SCEl")) break;
    }
    s.size = c - s.offset;
    scan_pos_ = c;
    streams_.push_back(s);
    return true;
}

const StreamInfo& StreamBank::stream(size_t index) {
    while (streams_.size() <= index)
        if (!index_next())
            throw std::out_of_range("Strombank " + path() + " hat nur " + std::to_string(streams_.size()) +
                                    " Ströme, verlangt " + std::to_string(index));
    return streams_[index];
}

size_t StreamBank::count() {
    while (index_next()) {
    }
    return streams_.size();
}

size_t StreamBank::padding_bytes() { return padding_; }

// ---------------------------------------------------------------------------------------------

StreamDecoder::StreamDecoder(ByteView data, const StreamInfo& info) : data_(data), info_(info) {
    if (info.header.codec != static_cast<uint8_t>(Codec::EaXa))
        throw std::runtime_error("Strom bei " + std::to_string(info.offset) + ": Codec " +
                                 std::to_string(info.header.codec) + " wird nicht unterstützt (nur 10, EA-XA)");
    if (info.header.channels > 8)
        throw std::runtime_error("Strom bei " + std::to_string(info.offset) + ": " +
                                 std::to_string(info.header.channels) + " Kanäle");
    rewind();
}

void StreamDecoder::rewind() {
    decoders_.assign(info_.header.channels, EaXaDecoder());
    chunk_pos_ = info_.first_chunk;
    ended_ = false;
    block_frames_ = block_read_ = 0;
    position_ = 0;
}

uint64_t StreamDecoder::clipped() const {
    uint64_t n = 0;
    for (const EaXaDecoder& d : decoders_) n += d.clipped();
    return n;
}

bool StreamDecoder::decode_next_block() {
    while (!ended_) {
        const size_t c = chunk_pos_;
        const uint32_t size = data_.read<uint32_t>(c + 4);
        const ByteView chunk = data_.sub(c, size);
        chunk_pos_ += size;
        if (tag_is(chunk, 0, "SCEl")) {
            ended_ = true;
            break;
        }
        if (!tag_is(chunk, 0, "SCDl")) continue;  // SCCl
        // Block (0x6505f0): +8 Probenzahl (Bit 31 ausgeblendet), +0xc je Kanal ein u32-Offset,
        // Kanaldaten ab +0xc + 4 * Kanäle + Offset.
        const size_t ch = info_.header.channels;
        const size_t frames = chunk.read<uint32_t>(8) & 0x7fffffffu;
        if (frames == 0) continue;
        block_.resize(frames * ch);
        const size_t base = 0xc + 4 * ch;
        for (size_t k = 0; k < ch; ++k) {
            const size_t off = chunk.read<uint32_t>(0xc + 4 * k);
            decoders_[k].decode(chunk, base + off, frames, block_.data() + k, ch);
        }
        block_frames_ = frames;
        block_read_ = 0;
        return true;
    }
    return false;
}

size_t StreamDecoder::read(int16_t* out, size_t frames) {
    const size_t ch = info_.header.channels;
    size_t done = 0;
    while (done < frames) {
        if (block_read_ == block_frames_ && !decode_next_block()) break;
        size_t n = block_frames_ - block_read_;
        if (n > frames - done) n = frames - done;
        std::memcpy(out + done * ch, block_.data() + block_read_ * ch, n * ch * sizeof(int16_t));
        block_read_ += n;
        done += n;
    }
    position_ += done;
    return done;
}

}  // namespace nfsu::audio
