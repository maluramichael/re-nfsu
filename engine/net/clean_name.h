#pragma once
#include <cstddef>
#include <string>

namespace nfsu::net {

// A name from the network: printable ASCII only, cut to max_bytes.
inline std::string clean_name(const std::string& raw, size_t max_bytes) {
    std::string out;
    for (const char c : raw) {
        const auto b = static_cast<unsigned char>(c);
        if (b >= 0x20 && b < 0x7f) out.push_back(c);
        if (out.size() >= max_bytes) break;
    }
    return out;
}

}  // namespace nfsu::net
