#pragma once
// Numbers with a range for the packets of a race. A reader of a value that is out of range or not a number at all
// marks the packet as bad.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "net/wire.h"

namespace nfsu::netrace {

class FieldWriter : public net::ByteWriter {
public:
    void real(float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        u32(bits);
    }
    // -1..1 in 16 bits
    void unit(float v) {
        const float clamped = std::fmax(-1.0f, std::fmin(1.0f, v));
        u16(static_cast<uint16_t>(std::lround((clamped + 1.0f) * kUnitSteps)));
    }
    static constexpr float kUnitSteps = 32767.0f;
};

class FieldReader : public net::ByteReader {
public:
    explicit FieldReader(const std::vector<uint8_t>& data) : ByteReader(data.data(), data.size()) {}

    float real(float limit) {
        const uint32_t bits = u32();
        float v = 0;
        std::memcpy(&v, &bits, sizeof(v));
        if (std::fabs(v) <= limit) return v;  // false for NaN
        valid_ = false;
        return 0;
    }
    float unit() {
        const uint16_t v = u16();
        return std::fmin(static_cast<float>(v) / FieldWriter::kUnitSteps - 1.0f, 1.0f);
    }
    uint8_t up_to(uint8_t limit) {
        const uint8_t v = u8();
        if (v > limit) valid_ = false;
        return v;
    }
    // An enumeration that counts from 0 to Last.
    template <auto Last>
    decltype(Last) one_of() {
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): up_to has checked it
        return static_cast<decltype(Last)>(up_to(static_cast<uint8_t>(Last)));
    }
    bool flag() { return up_to(1) != 0; }
    // A name of a car or a part: they become file names, so nothing but letters, digits and underscores.
    std::string identifier(size_t limit) {
        const std::string s = text();
        const auto allowed = [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        };
        if (s.size() > limit || !std::all_of(s.begin(), s.end(), allowed)) valid_ = false;
        return valid_ ? s : std::string();
    }
    void reject() { valid_ = false; }
    // Everything read, nothing left, every value good.
    [[nodiscard]] bool complete() const { return ok() && valid_ && remaining() == 0; }

private:
    bool valid_ = true;
};

}  // namespace nfsu::netrace
