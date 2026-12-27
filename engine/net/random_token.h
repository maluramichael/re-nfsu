#pragma once
#include <cstdint>
#include <random>

namespace nfsu::net {

// A number nobody else can guess. Not for the race itself, that has its own generator (core/xorshift.h).
inline uint64_t random_token() {
    std::random_device device;
    const uint64_t high = device();
    return high << 32 | device();
}

}  // namespace nfsu::net
