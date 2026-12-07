#include "audio/sound_bank.h"

#include <cstring>
#include <stdexcept>

#include "audio/ea_xa.h"
#include "core/file.h"

namespace nfsu::audio {

SoundBank SoundBank::load(const std::string& path) {
    SoundBank b;
    b.path_ = path;
    b.data_ = read_file(path);
    const ByteView d(b.data_.data(), b.data_.size());
    if (d.size < 0x28 || std::memcmp(d.data, "ABKC", 4) != 0) throw std::runtime_error("Keine ABKC-Datei: " + path);
    b.module_id_ = d.read<uint32_t>(0x10);
    if (d.read<uint32_t>(0x14) != d.size)
        throw std::runtime_error("ABKC: Dateigröße im Kopf (+0x14) passt nicht: " + path);
    b.bank_offset_ = d.read<uint32_t>(0x20);
    b.bank_size_ = d.read<uint32_t>(0x24);
    if (b.bank_offset_ == 0) {  // reine Codemodule (z. B. STRMBANK) haben keine Bank
        b.bank_size_ = 0;
        return b;
    }
    const ByteView bank = d.sub(b.bank_offset_, b.bank_size_);
    if (bank.size < 0x10 || std::memcmp(bank.data, "BNKl", 4) != 0)
        throw std::runtime_error("ABKC: kein BNKl bei +0x20: " + path);
    b.bank_version_ = bank.read<uint16_t>(4);
    const uint16_t slots = bank.read<uint16_t>(6);
    // Die Platztabelle beginnt bei +0x14 (+0x10 ist in allen Bänken null). Caliko06 liest ab +0x10 und verliert so
    // in jeder Bank die letzte Probe (gemessen: in allen 94 Bänken folgt hinter dem Ende noch ein "PT"-Kopf). Mit
    // +0x14 zählen die Plätze wie die Probenliste im Patch-Modul (FE_COMMON_MB: 1..12).
    for (uint32_t k = 0; k < slots; ++k) {
        const size_t p = 0x14 + 4 * size_t(k);
        const uint32_t rel = bank.read<uint32_t>(p);
        if (rel == 0) continue;
        BankSample s;
        s.slot = k;
        s.header = parse_pt_header(bank, p + rel);
        if (!s.header.has_data_offset || s.header.data_offset >= bank.size)
            throw std::runtime_error("BNKl Platz " + std::to_string(k) +
                                     ": Datenbeginn (Tag 0x88) fehlt oder liegt außerhalb: " + path);
        b.samples_.push_back(s);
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
