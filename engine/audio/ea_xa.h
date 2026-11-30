#pragma once
// EA-XA (Codec 10): ADPCM mit 28 Proben je Rahmen, ein Kanal je Dekoder.
// Nachgebaut nach Speed.exe 0x65fad0 (Rahmen) und 0x65f930 (Rohrahmen 0xEE), Tabellen in .rdata:
//   0x6eac18 Faktor für die letzte Probe   {0, 0.9375, 1.796875, 1.53125}
//   0x6eac28 Faktor für die vorletzte      {0, 0, -0.8125, -0.859375}
//   0x6eac38 16 x 16 Schrittwerte: Zeile s, Spalte n = (n als 4-Bit-Zahl mit Vorzeichen) * 2^(12 - s)
//            für s = 0..12, Zeilen 13..15 sind 0 (aus dem Speicherabbild gelesen und Wert für Wert geprüft).
// Rahmen: 1 Kopfbyte (oben Faktorindex 0..3, unten Verschiebung s), dann 14 Byte mit 28 Nibbles,
// das obere Nibble zuerst: 15 Byte. Kopfbyte 0xEE: Rohrahmen mit zwei Verlaufswerten und 28 Proben,
// alles 16 Bit big-endian: 61 Byte.
#include <cstddef>
#include <cstdint>

#include "core/bytes.h"

namespace nfsu::audio {

constexpr size_t kEaXaFrameSamples = 28;
constexpr size_t kEaXaFrameBytes = 15;
constexpr size_t kEaXaRawFrameBytes = 61;

class EaXaDecoder {
public:
    // Dekodiert so viele Rahmen ab src[offset], wie für `samples` Proben nötig sind, und schreibt genau
    // `samples` Proben nach out[0], out[stride], ... Gibt die verbrauchten Bytes zurück.
    // Der Verlauf bleibt über Aufrufe hinweg erhalten (das Spiel setzt ihn je Block nicht zurück).
    size_t decode(ByteView src, size_t offset, size_t samples, int16_t* out, size_t stride);

    void reset();

    // Proben, die beim Wandeln nach 16 Bit begrenzt werden mussten (Maß für Übersteuerung).
    uint64_t clipped() const { return clipped_; }

private:
    size_t decode_frame(ByteView src, size_t offset, float (&frame)[kEaXaFrameSamples]);
    int16_t to_pcm(float v);

    // Das Spiel rechnet in float und begrenzt den Verlauf nicht, erst die Ausgabe (0x65fad0).
    float hist1_ = 0;  // letzte Probe
    float hist2_ = 0;  // vorletzte Probe
    uint64_t clipped_ = 0;
};

}  // namespace nfsu::audio
