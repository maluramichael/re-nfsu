#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

namespace nfsu {

// Nicht besitzende Sicht auf einen Bytebereich (C++17 hat noch kein std::span).
struct ByteView {
    const uint8_t* data = nullptr;
    size_t size = 0;

    ByteView() = default;
    ByteView(const uint8_t* d, size_t n) : data(d), size(n) {}

    const uint8_t* begin() const { return data; }
    const uint8_t* end() const { return data + size; }
    bool empty() const { return size == 0; }

    ByteView sub(size_t offset, size_t count) const {
        if (offset > size || count > size - offset)
            throw std::out_of_range("ByteView::sub außerhalb des Bereichs");
        return {data + offset, count};
    }

    // Liest einen Wert ohne Ausrichtungsannahme (Spieldaten sind little-endian wie x86).
    template <typename T>
    T read(size_t offset) const {
        if (offset > size || sizeof(T) > size - offset)
            throw std::out_of_range("ByteView::read außerhalb des Bereichs");
        T v;
        std::memcpy(&v, data + offset, sizeof(T));
        return v;
    }

    // Nullterminierte Zeichenkette in einem Feld fester Länge.
    std::string read_string(size_t offset, size_t max_len) const {
        ByteView f = sub(offset, max_len);
        size_t n = 0;
        while (n < f.size && f.data[n] != 0) ++n;
        return std::string(reinterpret_cast<const char*>(f.data), n);
    }
};

inline size_t align_up(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

}  // namespace nfsu
