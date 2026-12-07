#include "validation/png.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace nfsu::validation {
namespace {

// Bits werden ab dem niederwertigsten Bit gefüllt (RFC 1951 Abschnitt 3.1.1).
class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
    void put(uint32_t bits, int count) {
        acc_ |= bits << used_;
        used_ += count;
        while (used_ >= 8) {
            out_.push_back(uint8_t(acc_));
            acc_ >>= 8;
            used_ -= 8;
        }
    }
    // Huffman-Codes stehen mit dem höchstwertigen Bit zuerst im Strom.
    void put_code(uint32_t code, int length) {
        uint32_t rev = 0;
        for (int i = 0; i < length; ++i) rev |= ((code >> i) & 1u) << (length - 1 - i);
        put(rev, length);
    }
    void flush() {
        if (used_ > 0) out_.push_back(uint8_t(acc_));
        acc_ = 0;
        used_ = 0;
    }

private:
    std::vector<uint8_t>& out_;
    uint32_t acc_ = 0;
    int used_ = 0;
};

// Feste Literal/Längen-Codes, RFC 1951 Abschnitt 3.2.6.
void put_literal(BitWriter& w, uint32_t sym) {
    if (sym < 144)
        w.put_code(0x30 + sym, 8);
    else if (sym < 256)
        w.put_code(0x190 + (sym - 144), 9);
    else if (sym < 280)
        w.put_code(sym - 256, 7);
    else
        w.put_code(0xc0 + (sym - 280), 8);
}

// Längen- und Abstandscodes, RFC 1951 Abschnitt 3.2.5.
constexpr uint16_t kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                      31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr uint8_t kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                      2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr uint16_t kDistBase[30] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                    33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

void put_match(BitWriter& w, uint32_t length, uint32_t distance) {
    int li = 28;
    while (kLengthBase[li] > length) --li;
    put_literal(w, 257 + li);
    w.put(length - kLengthBase[li], kLengthExtra[li]);
    int di = 29;
    while (kDistBase[di] > distance) --di;
    w.put_code(uint32_t(di), 5);
    w.put(distance - kDistBase[di], kDistExtra[di]);
}

constexpr uint32_t kWindow = 32768, kMinMatch = 3, kMaxMatch = 258, kMaxChain = 48;
constexpr uint32_t kHashBits = 15;

uint32_t hash3(const uint8_t* p) {
    return ((uint32_t(p[0]) << 10) ^ (uint32_t(p[1]) << 5) ^ p[2]) & ((1u << kHashBits) - 1);
}

void put_be32(std::vector<uint8_t>& v, uint32_t x) {
    for (int s = 24; s >= 0; s -= 8) v.push_back(uint8_t(x >> s));
}

void put_chunk(std::vector<uint8_t>& png, const char type[4], const std::vector<uint8_t>& data) {
    put_be32(png, uint32_t(data.size()));
    const size_t start = png.size();
    png.insert(png.end(), type, type + 4);
    png.insert(png.end(), data.begin(), data.end());
    put_be32(png, crc32(png.data() + start, png.size() - start));
}

uint8_t paeth(int a, int b, int c) {
    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return uint8_t(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

}  // namespace

uint32_t crc32(const uint8_t* data, size_t size, uint32_t crc) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

uint32_t adler32(const uint8_t* data, size_t size) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

std::vector<uint8_t> zlib_compress(const uint8_t* data, size_t size) {
    std::vector<uint8_t> out = {0x78, 0x01};  // Deflate, 32-KB-Fenster, schnellste Stufe (RFC 1950 Abschnitt 2.2)
    BitWriter w(out);
    w.put(1, 1);  // BFINAL
    w.put(1, 2);  // BTYPE 01: feste Huffman-Codes

    std::vector<int32_t> head(size_t(1) << kHashBits, -1);
    std::vector<int32_t> prev(kWindow, -1);
    size_t i = 0;
    auto insert = [&](size_t at) {
        if (at + kMinMatch > size) return;
        const uint32_t h = hash3(data + at);
        prev[at % kWindow] = head[h];
        head[h] = int32_t(at);
    };
    while (i < size) {
        uint32_t best_len = 0, best_dist = 0;
        if (i + kMinMatch <= size) {
            int32_t cand = head[hash3(data + i)];
            const uint32_t max_len = uint32_t(size - i < kMaxMatch ? size - i : kMaxMatch);
            for (uint32_t chain = 0; cand >= 0 && i - size_t(cand) <= kWindow - 1 && chain < kMaxChain; ++chain) {
                uint32_t len = 0;
                while (len < max_len && data[size_t(cand) + len] == data[i + len]) ++len;
                if (len > best_len) {
                    best_len = len;
                    best_dist = uint32_t(i - size_t(cand));
                    if (len == max_len) break;
                }
                const int32_t next = prev[size_t(cand) % kWindow];
                if (next >= cand) break;  // Eintrag wurde schon vom Ringpuffer überschrieben
                cand = next;
            }
        }
        if (best_len >= kMinMatch) {
            put_match(w, best_len, best_dist);
            for (uint32_t k = 0; k < best_len; ++k) insert(i + k);
            i += best_len;
        } else {
            put_literal(w, data[i]);
            insert(i);
            ++i;
        }
    }
    put_literal(w, 256);  // Blockende
    w.flush();
    put_be32(out, adler32(data, size));
    return out;
}

std::vector<uint8_t> encode_png(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgb) {
    const size_t stride = size_t(width) * 3;
    // Je Zeile ein Filterbyte und die gefilterten Bytes; Filter mit kleinster Betragssumme gewinnt.
    std::vector<uint8_t> raw;
    raw.reserve((stride + 1) * height);
    std::vector<uint8_t> candidate(stride), best(stride);
    const std::vector<uint8_t> zero(stride, 0);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* cur = rgb.data() + y * stride;
        const uint8_t* up = y ? rgb.data() + (y - 1) * stride : zero.data();
        uint64_t best_sum = UINT64_MAX;
        uint8_t best_filter = 0;
        for (uint8_t f = 0; f < 5; ++f) {
            uint64_t sum = 0;
            for (size_t x = 0; x < stride; ++x) {
                const int a = x >= 3 ? cur[x - 3] : 0, b = up[x], c = x >= 3 ? up[x - 3] : 0;
                uint8_t v = cur[x];
                switch (f) {
                    case 1:
                        v = uint8_t(v - a);
                        break;
                    case 2:
                        v = uint8_t(v - b);
                        break;
                    case 3:
                        v = uint8_t(v - ((a + b) >> 1));
                        break;
                    case 4:
                        v = uint8_t(v - paeth(a, b, c));
                        break;
                    default:
                        break;
                }
                candidate[x] = v;
                sum += v < 128 ? v : 256 - v;
            }
            if (sum < best_sum) {
                best_sum = sum;
                best_filter = f;
                best.swap(candidate);
            }
        }
        raw.push_back(best_filter);
        raw.insert(raw.end(), best.begin(), best.end());
    }

    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    std::vector<uint8_t> ihdr;
    put_be32(ihdr, width);
    put_be32(ihdr, height);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8 Bit, Farbtyp 2 (RGB), Deflate, Standardfilter, kein Zeilensprung
    put_chunk(png, "IHDR", ihdr);
    put_chunk(png, "IDAT", zlib_compress(raw.data(), raw.size()));
    put_chunk(png, "IEND", {});
    return png;
}

bool write_png(const std::string& path, uint32_t width, uint32_t height, const std::vector<uint8_t>& rgb) {
    if (rgb.size() != size_t(width) * height * 3) return false;
    const std::vector<uint8_t> png = encode_png(width, height, rgb);
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    return f && std::fwrite(png.data(), 1, png.size(), f.get()) == png.size();
}

}  // namespace nfsu::validation
