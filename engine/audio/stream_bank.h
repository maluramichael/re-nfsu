#pragma once
// Strombänke .ast (SNDSTREAMS/*.ast, SpeechStreams/*.ast): EA-Ströme lückenlos hintereinander,
// dazwischen nur Nullbytes. Ein Strom: SCHl (Kopf "PT"), SCCl (Blockzahl), SCDl..., SCEl.
// Chunk = 4 Byte Kennung + u32 Größe einschließlich der 8 Kopfbytes.
// Quelle: Caliko06 docs/re/sound.md Abschnitt 1, tools/re/ast.py (deckt 100 % der Bytes aller fünf
// Dateien ab); Blockaufbau aus Speed.exe 0x6505f0 (siehe StreamDecoder).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "audio/ea_xa.h"
#include "audio/mapped_file.h"
#include "audio/pt_header.h"

namespace nfsu::audio {

struct StreamInfo {
    size_t offset = 0;          // Dateiposition des SCHl
    size_t size = 0;            // SCHl bis einschließlich SCEl
    size_t first_chunk = 0;     // erster Chunk nach dem SCHl
    SoundHeader header;
    uint32_t block_count = 0;   // Anzahl SCDl
    uint32_t scc_value = 0;     // Wert im SCCl (gemessen: immer gleich block_count)
    uint64_t block_samples = 0; // Summe der Probenzahlen aller SCDl (gemessen: gleich Tag 0x85)

    double seconds() const { return double(header.sample_count) / header.rate; }
};

class StreamBank {
public:
    // Blendet die Datei ein; der Index entsteht erst bei Bedarf (stream(), count()).
    explicit StreamBank(const std::string& path);

    // Strom i. Indiziert nur so weit wie nötig: Lied 20 der Musik liegt rund 100 MB tief.
    // Wirft std::out_of_range, wenn die Datei weniger Ströme hat.
    const StreamInfo& stream(size_t index);
    // Indiziert die ganze Datei und prüft jedes Byte (Chunks oder Nullfüllung).
    size_t count();
    size_t padding_bytes();  // Nullfüllung zwischen den Strömen (nach count() vollständig)

    ByteView data() const { return file_.view(); }
    const std::string& path() const { return file_.path(); }

private:
    bool index_next();

    MappedFile file_;
    std::vector<StreamInfo> streams_;
    size_t scan_pos_ = 0;
    size_t padding_ = 0;
    bool scan_done_ = false;
};

// Dekodiert einen Strom der Reihe nach zu 16-Bit-PCM, Kanäle verschränkt.
// Nur Codec 10 (EA-XA): alle 759 Ströme der Spieldaten tragen keinen Tag 0xA0, also die Vorgabe 10.
class StreamDecoder {
public:
    // `data` muss so lange leben wie der Dekoder (StreamBank::data()).
    StreamDecoder(ByteView data, const StreamInfo& info);

    // Bis zu `frames` Zeitpunkte nach out (frames * channels() Werte). 0 am Ende des Stroms.
    size_t read(int16_t* out, size_t frames);
    void rewind();

    int channels() const { return info_.header.channels; }
    uint32_t rate() const { return info_.header.rate; }
    uint64_t length() const { return info_.header.sample_count; }
    uint64_t position() const { return position_; }
    uint64_t clipped() const;

private:
    bool decode_next_block();

    ByteView data_;
    StreamInfo info_;
    size_t chunk_pos_ = 0;
    bool ended_ = false;
    std::vector<EaXaDecoder> decoders_;
    std::vector<int16_t> block_;  // dekodierter Block, verschränkt
    size_t block_frames_ = 0;
    size_t block_read_ = 0;
    uint64_t position_ = 0;
};

}  // namespace nfsu::audio
