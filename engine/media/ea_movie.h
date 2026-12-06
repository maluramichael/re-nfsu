#pragma once
// Behälter der Filme (Movies/*.mad): eine Folge von Chunks {4 Byte Kennung, u32 Größe samt Kopf, Daten},
// Bilder und Ton verschränkt (MultimediaWiki "Electronic Arts Formats"):
//   MADk/MADm/MADe  je ein Bild (mad_decoder.h)
//   SCHl            Tonkopf "PT" (audio/pt_header.h), SCCl Blockzahl, SCDl Tonblock (audio/scdl.h), SCEl Ende
// Hinter SCEl können noch Bilder stehen (GR07_GOD.mad: zwei); ffmpeg 7.1.1 verwirft sie, hier gehören sie dazu.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "audio/pt_header.h"
#include "audio/sound_bank.h"
#include "core/bytes.h"

namespace nfsu::media {

class EaMovie {
public:
    // Übernimmt den Dateiinhalt und legt die Chunks fest. Wirft std::runtime_error, wenn es kein Film ist.
    explicit EaMovie(std::vector<uint8_t> file);

    int width() const { return width_; }
    int height() const { return height_; }
    // Bilddauer. Der Kopf sagt 33 ms, die Tonspuren sind aber genau Bildzahl * 1001/30000 s lang (17 von 22
    // Filmen auf die Millisekunde, z. B. e3_title.mad: 2426 Bilder, 80,948 s): 33 gilt als 29,97 Bilder/s.
    double frame_seconds() const { return frame_ms_ == 33 ? 1001.0 / 30000.0 : frame_ms_ / 1000.0; }
    size_t frame_count() const { return frames_.size(); }
    // Der ganze Chunk eines Bildes für MadDecoder::decode.
    ByteView video_chunk(size_t index) const;

    bool has_audio() const { return !blocks_.empty(); }
    uint32_t audio_rate() const { return sound_.rate; }
    int audio_channels() const { return sound_.channels; }
    // Die ganze Tonspur (größter Film: 81 s Stereo, 14 MB). Dekodiert mit audio::EaXaDecoder wie das Spiel.
    audio::PcmSound decode_audio() const;
    // Die Tonblöcke (SCDl) in Dateireihenfolge, für Prüfungen.
    size_t audio_block_count() const { return blocks_.size(); }
    ByteView audio_block(size_t index) const;

    // Länge in Sekunden: das längere von Bild und Ton (THX_logo.mad: der Ton klingt 1 s über das Bild hinaus).
    double duration() const;

private:
    struct Span {
        size_t offset = 0;
        size_t size = 0;
    };

    std::vector<uint8_t> file_;
    std::vector<Span> frames_;
    std::vector<Span> blocks_;
    audio::SoundHeader sound_;
    uint64_t audio_samples_ = 0;  // je Kanal, Summe über die Blöcke
    int width_ = 0;
    int height_ = 0;
    uint16_t frame_ms_ = 0;
};

}  // namespace nfsu::media
