#include "audio/sound_bank.h"

#include <cstring>
#include <optional>
#include <stdexcept>

#include "audio/ea_xa.h"
#include "core/file.h"

namespace nfsu::audio {

namespace {

// Pure code modules such as STRMBANK have none.
std::optional<ByteView> find_bank(ByteView file) {
    const uint32_t offset = file.read<uint32_t>(0x20);
    if (offset == 0) return std::nullopt;
    const ByteView bank = file.sub(offset, file.read<uint32_t>(0x24));
    if (bank.size < 0x10 || std::memcmp(bank.data, "BNKl", 4) != 0) throw std::runtime_error("no BNKl at +0x20");
    return bank;
}

}  // namespace

std::vector<BankSample> read_bank_samples(ByteView file) {
    const std::optional<ByteView> bank = find_bank(file);
    if (!bank) return {};
    // The table of places begins at +0x14 (+0x10 is zero in all banks). Caliko06 reads from +0x10 and so loses the last
    // sample of every bank (measured: in all 94 banks one more "PT" header follows the end). With +0x14 the places
    // count like the sample list in the patch module (FE_COMMON_MB: 1..12).
    std::vector<BankSample> samples;
    const uint16_t slots = bank->read<uint16_t>(6);
    for (uint32_t k = 0; k < slots; ++k) {
        const size_t p = 0x14 + 4 * size_t(k);
        const uint32_t rel = bank->read<uint32_t>(p);
        if (rel == 0) continue;
        const BankSample s{k, parse_pt_header(*bank, p + rel)};
        if (!s.header.has_data_offset || s.header.data_offset >= bank->size)
            throw std::runtime_error("BNKl place " + std::to_string(k) + ": start of the data (tag 0x88) out of range");
        samples.push_back(s);
    }
    return samples;
}

SoundBank SoundBank::load(const std::string& path) {
    SoundBank b;
    b.path_ = path;
    b.data_ = read_file(path);
    const ByteView d(b.data_.data(), b.data_.size());
    if (d.size < 0x28 || std::memcmp(d.data, "ABKC", 4) != 0) throw std::runtime_error("Keine ABKC-Datei: " + path);
    b.module_id_ = d.read<uint32_t>(0x10);
    if (d.read<uint32_t>(0x14) != d.size)
        throw std::runtime_error("ABKC: Dateigröße im Kopf (+0x14) passt nicht: " + path);
    if (const std::optional<ByteView> bank = find_bank(d)) {
        b.bank_offset_ = static_cast<size_t>(bank->data - d.data);
        b.bank_size_ = bank->size;
        b.bank_version_ = bank->read<uint16_t>(4);
    }
    try {
        b.samples_ = read_bank_samples(d);
    } catch (const std::exception& e) {
        throw std::runtime_error(path + ": " + e.what());
    }
    return b;
}

const BankSample* SoundBank::find_slot(uint32_t slot) const {
    for (const BankSample& s : samples_)
        if (s.slot == slot) return &s;
    return nullptr;
}

PcmSound SoundBank::decode(const BankSample& sample) const {
    const SoundHeader& h = sample.header;
    const ByteView bank = ByteView(data_.data(), data_.size()).sub(bank_offset_, bank_size_);
    PcmSound out;
    out.rate = h.rate;
    out.channels = h.channels;
    out.looped = h.has_loop;
    out.loop_start = h.loop_start;
    out.loop_end = h.loop_end;
    const size_t n = size_t(h.sample_count) * h.channels;
    out.samples.resize(n);
    last_clipped_ = 0;
    if (h.codec == static_cast<uint8_t>(Codec::Pcm16)) {
        const ByteView src = bank.sub(h.data_offset, n * 2);
        std::memcpy(out.samples.data(), src.data, n * 2);  // little-endian wie x86
    } else if (h.codec == static_cast<uint8_t>(Codec::EaXa)) {
        if (h.channels != 1)  // in allen 106 Bänken einkanalig; mehrkanalige Anordnung nicht belegt
            throw std::runtime_error("EA-XA mit " + std::to_string(h.channels) + " Kanälen in " + path_);
        EaXaDecoder dec;
        dec.decode(bank, h.data_offset, h.sample_count, out.samples.data(), 1);
        last_clipped_ = dec.clipped();
    } else {
        throw std::runtime_error("Codec " + std::to_string(h.codec) + " in Bank " + path_ + " nicht unterstützt");
    }
    if (out.looped && (out.loop_end >= h.sample_count || out.loop_start > out.loop_end))
        throw std::runtime_error("Schleife außerhalb der Probe in " + path_ + ", Platz " + std::to_string(sample.slot));
    return out;
}

}  // namespace nfsu::audio
