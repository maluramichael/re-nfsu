#include "audio/ea_xa.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace nfsu::audio {
namespace {

// 0x6eac18 und 0x6eac28 (siehe ea_xa.h).
constexpr float kCoefLast[4] = {0.0f, 0.9375f, 1.796875f, 1.53125f};
constexpr float kCoefBefore[4] = {0.0f, 0.0f, -0.8125f, -0.859375f};

// Zeile s der Tabelle 0x6eac38: Nibble mit Vorzeichen mal 2^(12 - s), ab s = 13 null.
float step_value(unsigned nibble, unsigned shift) {
    if (shift > 12) return 0.0f;
    const int n = nibble >= 8 ? static_cast<int>(nibble) - 16 : static_cast<int>(nibble);
    return std::ldexp(static_cast<float>(n), 12 - static_cast<int>(shift));
}

int16_t read_be16(ByteView v, size_t offset) {
    const uint8_t* p = v.sub(offset, 2).data;
    return static_cast<int16_t>((p[0] << 8) | p[1]);
}

}  // namespace

void EaXaDecoder::reset() {
    hist1_ = hist2_ = 0;
    clipped_ = 0;
}

int16_t EaXaDecoder::to_pcm(float v) {
    // Begrenzung auf 16 Bit, Rundung zur Null. Wie das Spiel die float-Proben im Mischer wandelt,
    // ist nicht geprüft (Annahme); die Abweichung liegt unter einer Stufe.
    if (v > 32767.0f) {
        ++clipped_;
        return 32767;
    }
    if (v < -32768.0f) {
        ++clipped_;
        return -32768;
    }
    return static_cast<int16_t>(v);
}

size_t EaXaDecoder::decode_frame(ByteView src, size_t offset, float (&frame)[kEaXaFrameSamples]) {
    const uint8_t head = src.read<uint8_t>(offset);
    if (head == 0xEE) {
        // 0x65f930: Verlauf aus Byte 1..2 (letzte) und 3..4 (vorletzte), dann 28 Rohproben.
        src.sub(offset, kEaXaRawFrameBytes);
        hist1_ = read_be16(src, offset + 1);
        hist2_ = read_be16(src, offset + 3);
        for (size_t i = 0; i < kEaXaFrameSamples; ++i) frame[i] = read_be16(src, offset + 5 + 2 * i);
        // 0x65fad0 schreibt nach dem Rohrahmen den Verlauf über die Ausgabeproben 26 (vorletzte) und
        // 27 (letzte). Gemessen an der Musik weicht der gespeicherte Verlauf in 71 von 204 Rohrahmen
        // von den Rohproben ab; die Ausgabe folgt wie im Spiel dem Verlauf.
        frame[kEaXaFrameSamples - 2] = hist2_;
        frame[kEaXaFrameSamples - 1] = hist1_;
        return kEaXaRawFrameBytes;
    }
    const unsigned coef = head >> 4;
    if (coef > 3)
        throw std::runtime_error("EA-XA: Faktorindex " + std::to_string(coef) + " bei " + std::to_string(offset));
    const unsigned shift = head & 0x0f;
    const float c1 = kCoefLast[coef];
    const float c2 = kCoefBefore[coef];
    const uint8_t* p = src.sub(offset, kEaXaFrameBytes).data + 1;
    for (size_t i = 0; i < kEaXaFrameSamples; ++i) {
        const unsigned nibble = (i & 1) ? (p[i / 2] & 0x0f) : (p[i / 2] >> 4);
        // Reihenfolge der Summanden wie in 0x65fad0: last*c1 + Schritt + before*c2.
        const float s = hist1_ * c1 + step_value(nibble, shift) + hist2_ * c2;
        hist2_ = hist1_;
        hist1_ = s;
        frame[i] = s;
    }
    return kEaXaFrameBytes;
}

size_t EaXaDecoder::decode(ByteView src, size_t offset, size_t samples, int16_t* out, size_t stride) {
    const size_t start = offset;
    float frame[kEaXaFrameSamples];
    size_t done = 0;
    while (done < samples) {
        offset += decode_frame(src, offset, frame);
        const size_t n = samples - done < kEaXaFrameSamples ? samples - done : kEaXaFrameSamples;
        for (size_t i = 0; i < n; ++i) out[(done + i) * stride] = to_pcm(frame[i]);
        done += n;
    }
    return offset - start;
}

}  // namespace nfsu::audio
