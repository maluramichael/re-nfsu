#pragma once
// Bitstrom der MAD-Bilder: 16-Bit-Wörter little-endian, in jedem Wort das höchste Bit zuerst
// (MultimediaWiki "Electronic Arts MAD").
#include <cstddef>
#include <cstdint>

#include "core/bytes.h"

namespace nfsu::media {

class MadBitReader {
public:
    explicit MadBitReader(ByteView data) : next_(data.data), end_(data.data + (data.size & ~size_t(1))) {}

    // Die nächsten n Bits (1..16), ohne sie zu verbrauchen. Hinter dem Ende kommen Nullen.
    uint32_t peek(int n) {
        while (count_ <= 16) {
            uint32_t word = 0;
            if (next_ != end_) {
                word = uint32_t(next_[0]) | (uint32_t(next_[1]) << 8);
                next_ += 2;
            }
            cache_ |= word << (16 - count_);
            count_ += 16;
        }
        return cache_ >> (32 - n);
    }
    // Nur nach peek mit mindestens n Bits.
    void skip(int n) {
        cache_ <<= n;
        count_ -= n;
    }
    uint32_t get(int n) {
        const uint32_t v = peek(n);
        skip(n);
        return v;
    }
    // n Bits als Zahl im Zweierkomplement.
    int get_signed(int n) {
        const int v = int(get(n));
        return v >= (1 << (n - 1)) ? v - (1 << n) : v;
    }

private:
    const uint8_t* next_;
    const uint8_t* end_;
    uint32_t cache_ = 0;  // ungelesene Bits linksbündig
    int count_ = 0;
};

}  // namespace nfsu::media
