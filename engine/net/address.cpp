#include "net/address.h"

#include <charconv>
#include <system_error>

namespace nfsu::net {

namespace {

// Takes a decimal number up to max off the front of text.
std::optional<uint32_t> take_number(std::string_view* text, uint32_t max) {
    uint32_t value = 0;
    const char* const begin = text->data();
    const auto [end, error] = std::from_chars(begin, begin + text->size(), value);
    if (error != std::errc() || value > max) return std::nullopt;
    text->remove_prefix(size_t(end - begin));
    return value;
}

bool take_char(std::string_view* text, char c) {
    if (text->empty() || text->front() != c) return false;
    text->remove_prefix(1);
    return true;
}

}  // namespace

std::string ip_string(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) +
           "." + std::to_string(ip & 255);
}

std::string address_string(const NetAddress& addr) {
    return ip_string(addr.ip) + ":" + std::to_string(addr.port);
}

std::optional<NetAddress> parse_address(std::string_view text, uint16_t default_port) {
    NetAddress addr{0, default_port};
    for (int part = 0; part < 4; ++part) {
        if (part > 0 && !take_char(&text, '.')) return std::nullopt;
        const auto byte = take_number(&text, 255);
        if (!byte) return std::nullopt;
        addr.ip = addr.ip << 8 | *byte;
    }
    if (take_char(&text, ':')) {
        const auto port = take_number(&text, 65535);
        if (!port) return std::nullopt;
        addr.port = uint16_t(*port);
    }
    if (!text.empty() || !addr.valid()) return std::nullopt;
    return addr;
}

}  // namespace nfsu::net
