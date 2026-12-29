#pragma once
// Soundbänke .abk (Sound/**): ein x86-Codemodul ("Patch", wird NICHT ausgeführt, sound_patch.h reads the engine ones)
// und eine BNKl-Bank mit kurzen Proben. Hier werden nur die Daten gelesen. Quelle: Caliko06 docs/re/sound.md Abschnitt
// 1, tools/re/abkbank.py:
//   ABKC-Kopf: +0x10 Modulnummer, +0x14 Dateigröße, +0x18 Kopfgröße, +0x20/+0x24 Bank-Offset/-Größe.
//   BNKl: u16 Version (5), u16 Platzzahl, u32 Größe; ab +0x14 je Platz ein u32-Offset relativ zum Platz
//   selbst (0 = leer) auf einen Tonkopf "PT" (pt_header.h). Tag 0x88 = Datenbeginn relativ zum BNKl.
//   (Caliko06 beginnt bei +0x10, siehe sound_bank.cpp.) Platz 0 ist immer leer, Proben ab Platz 1.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/pt_header.h"
#include "core/bytes.h"

namespace nfsu::audio {

// Dekodierte Probe im Speicher, Kanäle verschränkt.
struct PcmSound {
    uint32_t rate = 22050;
    int channels = 1;
    std::vector<int16_t> samples;
    bool looped = false;
    uint32_t loop_start = 0;  // erste Probe der Schleife
    uint32_t loop_end = 0;    // letzte Probe der Schleife (einschließlich, Tag 0x87)

    size_t frames() const { return channels ? samples.size() / channels : 0; }
};

struct BankSample {
    uint32_t slot = 0;  // Platz in der BNKl-Tabelle
    SoundHeader header;
};

// The samples in the bank of an .abk file, empty if it has none. Throws std::runtime_error.
std::vector<BankSample> read_bank_samples(ByteView file);

class SoundBank {
public:
    // Liest die ganze Datei. Wirft std::runtime_error bei falschem Aufbau.
    static SoundBank load(const std::string& path);

    uint32_t module_id() const { return module_id_; }
    bool has_bank() const { return bank_size_ != 0; }
    uint16_t bank_version() const { return bank_version_; }
    const std::vector<BankSample>& samples() const { return samples_; }
    const BankSample* find_slot(uint32_t slot) const;

    // Codec 8 (PCM 16 Bit LE) und 10 (EA-XA). Wirft für andere Codecs.
    PcmSound decode(const BankSample& sample) const;
    // Begrenzte Proben beim letzten EA-XA-Dekodieren (Übersteuerungsmaß, für Tests).
    uint64_t last_clipped() const { return last_clipped_; }

    const std::string& path() const { return path_; }

private:
    std::string path_;
    std::vector<uint8_t> data_;
    uint32_t module_id_ = 0;
    size_t bank_offset_ = 0;
    size_t bank_size_ = 0;
    uint16_t bank_version_ = 0;
    std::vector<BankSample> samples_;
    mutable uint64_t last_clipped_ = 0;
};

}  // namespace nfsu::audio
