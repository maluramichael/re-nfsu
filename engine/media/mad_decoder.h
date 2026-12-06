#pragma once
// Bilddecoder für EA MAD ("Madcow"), das Video der Filme in Movies/*.mad. Ohne Windows und Direct3D.
// Beschreibung: MultimediaWiki "Electronic Arts MAD"; Verhalten an ffmpeg 7.1.1 (eamad.c, eaidct.c) nachgelesen
// und Bild für Bild dagegen geprüft (tests/test_movie.cpp). Es ist kein Code von dort übernommen.
//
// Ein Bild ist ein Chunk:
//   +0 "MADk" (nur Intra), "MADm" (mit Bezug) oder "MADe" (mit Bezug, selbst nie Bezug), +4 Größe,
//   +14 u16 Bilddauer in ms, +16 u16 Breite, +18 u16 Höhe, +21 u8 Quantisierer, +24 Bitstrom (bit_reader.h).
// Makroblöcke 16 x 16 zeilenweise, je vier Helligkeits- und zwei Farbblöcke 8 x 8 (4:2:0). Ein Block ist
// entweder neu (DCT wie in MPEG-1) oder aus dem Bezugsbild um einen Vektor verschoben und aufgehellt.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace nfsu::media {

// Planares YUV 4:2:0, Videobereich (Schwarz = 16), ohne Zeilenfüllung.
struct YuvFrame {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> y;     // width * height
    std::vector<uint8_t> u, v;  // je width/2 * height/2
};

struct MadHeader {
    char type = 0;  // 'k', 'm' oder 'e'
    uint16_t frame_ms = 0;
    int width = 0;
    int height = 0;
    int quantiser = 0;
};

constexpr size_t kMadHeaderBytes = 24;

// Liest den Kopf eines Bild-Chunks. Wirft std::runtime_error, wenn es keiner ist oder die Maße unbrauchbar sind
// (Vielfache von 16 bis 1024; die Filme des Spiels sind 512 x 256 und 512 x 512).
MadHeader read_mad_header(ByteView chunk);

class MadDecoder {
public:
    // Dekodiert das Bild eines Chunks. Die Referenz gilt bis zum nächsten Aufruf. Wirft bei kaputten Daten.
    const YuvFrame& decode(ByteView chunk);

private:
    void resize(int width, int height);

    // Zwei Puffer: ref_ zeigt auf das Bezugsbild, der andere nimmt das neue Bild auf.
    YuvFrame frames_[2];
    int ref_ = 0;
};

}  // namespace nfsu::media
