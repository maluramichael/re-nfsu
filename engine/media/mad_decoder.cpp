#include "media/mad_decoder.h"

#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

#include "media/bit_reader.h"
#include "media/mpeg1_ac.h"

namespace nfsu::media {
namespace {

// Standard-Intramatrix aus ISO 11172-2, zeilenweise.
constexpr int kIntraMatrix[64] = {8,  16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37,
                                  19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
                                  22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58,
                                  26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};

// Zickzack-Reihenfolge der Koeffizienten (Position im Bitstrom -> Platz im 8x8-Block) und die Kehrwerte der
// AAN-Skalierung in 1/4096, mit denen die Quantisierung in die IDCT unten eingerechnet wird.
struct BlockTables {
    std::array<uint8_t, 64> zigzag{};
    std::array<int, 64> inverse_aan{};

    BlockTables() {
        int n = 0;
        for (int diagonal = 0; diagonal < 15; ++diagonal) {
            const int low = diagonal < 8 ? 0 : diagonal - 7;
            const int high = diagonal - low;
            for (int step = 0; step <= high - low; ++step) {
                const int row = (diagonal & 1) ? low + step : high - step;
                zigzag[size_t(n++)] = uint8_t(row * 8 + diagonal - row);
            }
        }
        double scale[8] = {1.0};
        for (int k = 1; k < 8; ++k) scale[k] = std::cos(k * 3.14159265358979323846 / 16.0) * std::sqrt(2.0);
        for (int i = 0; i < 64; ++i) inverse_aan[size_t(i)] = int(std::lround(4096.0 / (scale[i / 8] * scale[i % 8])));
    }
};

const BlockTables& block_tables() {
    static const BlockTables tables;
    return tables;
}

using Block = std::array<int16_t, 64>;

uint8_t clip_pixel(int v) {
    return uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// Eine Zeile oder Spalte der Ganzzahl-IDCT, die EA in TGQ, TQI und MAD benutzt (AAN-Schema, Festkomma 8/9 Bit).
// Die Reihenfolge der Schiebungen bestimmt die Rundung und damit die Bitgleichheit.
inline void idct8(const int16_t* in, int step, int (&out)[8]) {
    const int s17 = in[1 * step] + in[7 * step], d17 = in[1 * step] - in[7 * step];
    const int s53 = in[5 * step] + in[3 * step], d53 = in[5 * step] - in[3 * step];
    const int s26 = in[2 * step] + in[6 * step];
    const int d26 = (181 * (in[2 * step] - in[6 * step])) >> 8;  // 181/256 = 1/sqrt(2)
    const int s04 = in[0] + in[4 * step], d04 = in[0] - in[4 * step];

    const int even[4] = {s04 + s26 + d26, d04 + d26, d04 - d26, s04 - s26 - d26};
    const int low = ((669 - 196) * d17 - 196 * d53) >> 9;
    const int high = ((277 + 196) * d53 + 196 * d17) >> 9;
    const int middle = (181 * (s17 - s53)) >> 8;
    const int odd[4] = {low + s17 + s53, low + middle, high + middle, high};
    for (int i = 0; i < 4; ++i) {
        out[i] = even[i] + odd[i];
        out[7 - i] = even[i] - odd[i];
    }
}

// Erst die Spalten (Zwischenwerte in 16 Bit), dann die Zeilen mit Division durch 16 und Begrenzung.
void idct_put(Block& block, uint8_t* dst, int stride) {
    block[0] = int16_t(block[0] + 4);
    Block columns;
    int out[8];
    for (int x = 0; x < 8; ++x) {
        const int16_t* in = block.data() + x;
        if (!(in[8] | in[16] | in[24] | in[32] | in[40] | in[48] | in[56])) {  // nur Gleichanteil
            for (int y = 0; y < 8; ++y) columns[size_t(y * 8 + x)] = in[0];
            continue;
        }
        idct8(in, 8, out);
        for (int y = 0; y < 8; ++y) columns[size_t(y * 8 + x)] = int16_t(out[y]);
    }
    for (int y = 0; y < 8; ++y) {
        idct8(columns.data() + y * 8, 1, out);
        for (int x = 0; x < 8; ++x) dst[y * stride + x] = clip_pixel(out[x] >> 4);
    }
}

// Betrag eines Wechselanteils nach der Quantisierung, immer ungerade gemacht.
int dequantise(int magnitude, int quant) {
    return (((magnitude * quant) >> 4) - 1) | 1;
}

void read_intra_block(MadBitReader& bits, const std::array<int, 64>& quant, Block& block) {
    block.fill(0);
    block[0] = int16_t((128 + bits.get_signed(8)) * quant[0]);
    const std::array<uint8_t, 64>& zigzag = block_tables().zigzag;
    int position = 0;
    for (;;) {
        const AcSymbol symbol = read_ac_symbol(bits);
        if (symbol.kind == AcSymbol::EndOfBlock) return;
        if (symbol.kind == AcSymbol::Invalid) throw std::runtime_error("MAD: ungültiger Code im Block");
        // Escape bei MAD: 10 Bit Wert mit Vorzeichen, dann 6 Bit Lauf.
        const bool escape = symbol.kind == AcSymbol::Escape;
        const int raw = escape ? bits.get_signed(10) : int(symbol.level);
        const int run = escape ? int(bits.get(6)) : int(symbol.run);
        position += run + 1;
        if (position > 63) throw std::runtime_error("MAD: Block hat mehr als 64 Koeffizienten");
        const int at = zigzag[size_t(position)];
        const bool negative = escape ? raw < 0 : bits.get(1) != 0;
        const int level = dequantise(raw < 0 ? -raw : raw, quant[size_t(at)]);
        block[size_t(at)] = int16_t(negative ? -level : level);
    }
}

// Verschiebung oder Helligkeit: 0 -> 0, 10xxxx -> 1..16, 11xxxx -> -16..-1.
int read_motion(MadBitReader& bits) {
    if (!bits.get(1)) return 0;
    const int base = bits.get(1) ? -17 : 0;
    return base + int(bits.get(4)) + 1;
}

struct Plane {
    uint8_t* data;
    const uint8_t* reference;
    int width;
    int height;
};

// 8x8 aus dem Bezugsbild holen und um add aufhellen. Die Quelle wird wie bei ffmpeg als laufende Adresse
// geprüft: Liegt sie vor dem Bild oder reicht sie darüber hinaus, bleibt der Zielblock unverändert.
void copy_block(const Plane& plane, int x, int y, int dx, int dy, int add) {
    const int source = (y + dy) * plane.width + x + dx;
    if (source < 0 || source >= (plane.height - 7) * plane.width - 7) return;
    for (int row = 0; row < 8; ++row) {
        const uint8_t* from = plane.reference + source + row * plane.width;
        uint8_t* to = plane.data + (y + row) * plane.width + x;
        for (int col = 0; col < 8; ++col) to[col] = clip_pixel(from[col] + add);
    }
}

}  // namespace

MadHeader read_mad_header(ByteView chunk) {
    if (chunk.size < kMadHeaderBytes || std::memcmp(chunk.data, "MAD", 3) != 0)
        throw std::runtime_error("MAD: kein Bild-Chunk");
    MadHeader h;
    h.type = char(chunk.data[3]);
    if (h.type != 'k' && h.type != 'm' && h.type != 'e') throw std::runtime_error("MAD: unbekannte Bildart");
    h.frame_ms = chunk.read<uint16_t>(14);
    h.width = chunk.read<uint16_t>(16);
    h.height = chunk.read<uint16_t>(18);
    h.quantiser = chunk.read<uint8_t>(21);
    if (h.width < 16 || h.height < 16 || h.width > 1024 || h.height > 1024 || h.width % 16 || h.height % 16)
        throw std::runtime_error("MAD: Bildmaße " + std::to_string(h.width) + " x " + std::to_string(h.height));
    return h;
}

void MadDecoder::resize(int width, int height) {
    // Ein Bild mit Bezug am Anfang sieht ein schwarzes Bezugsbild (Y 0, Farbe neutral), wie bei ffmpeg.
    for (YuvFrame& f : frames_) {
        f.width = width;
        f.height = height;
        f.y.assign(size_t(width) * height, 0);
        f.u.assign(size_t(width / 2) * (height / 2), 128);
        f.v.assign(size_t(width / 2) * (height / 2), 128);
    }
}

const YuvFrame& MadDecoder::decode(ByteView chunk) {
    const MadHeader header = read_mad_header(chunk);
    if (header.width != frames_[0].width || header.height != frames_[0].height) resize(header.width, header.height);

    const BlockTables& tables = block_tables();
    std::array<int, 64> quant;
    quant[0] = (tables.inverse_aan[0] * kIntraMatrix[0]) >> 11;
    for (size_t i = 1; i < 64; ++i)
        quant[i] = int16_t((tables.inverse_aan[i] * kIntraMatrix[i] * header.quantiser + 32) >> 10);

    const int target = ref_ ^ 1;
    YuvFrame& out = frames_[target];
    const YuvFrame& ref = frames_[ref_];
    const int half = out.width / 2;
    const Plane planes[3] = {{out.y.data(), ref.y.data(), out.width, out.height},
                             {out.u.data(), ref.u.data(), half, out.height / 2},
                             {out.v.data(), ref.v.data(), half, out.height / 2}};

    MadBitReader bits(chunk.sub(kMadHeaderBytes, chunk.size - kMadHeaderBytes));
    const bool predicted = header.type != 'k';
    Block block;
    for (int my = 0; my < out.height / 16; ++my) {
        for (int mx = 0; mx < out.width / 16; ++mx) {
            // Welche Blöcke aus dem Bezugsbild kommen: "1" alle sechs, "01" + 6 Bit Maske, "00" keiner.
            unsigned moved = 0;
            int dx = 0, dy = 0;
            if (predicted) {
                bool has_vector = true;
                if (bits.get(1))
                    moved = 63;
                else if (bits.get(1))
                    moved = bits.get(6);
                else
                    has_vector = false;
                if (has_vector) {
                    dx = read_motion(bits);
                    dy = read_motion(bits);
                }
            }
            for (int b = 0; b < 6; ++b) {
                const Plane& plane = planes[b < 4 ? 0 : b - 3];
                const int x = b < 4 ? mx * 16 + (b & 1) * 8 : mx * 8;
                const int y = b < 4 ? my * 16 + (b >> 1) * 8 : my * 8;
                if (moved & (1u << b)) {
                    const int add = 2 * read_motion(bits);
                    copy_block(plane, x, y, b < 4 ? dx : dx / 2, b < 4 ? dy : dy / 2, add);
                } else {
                    read_intra_block(bits, quant, block);
                    idct_put(block, plane.data + y * plane.width + x, plane.width);
                }
            }
        }
    }
    if (header.type != 'e') ref_ = target;
    return out;
}

}  // namespace nfsu::media
