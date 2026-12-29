#pragma once
// The clock of the host as a player sees it. Every state packet carries the time of its sender, and the host answers
// with the time of the player's last packet and how long he had it. Half of the way there and back is the latency, as
// in Speed.exe 1.4 (0x547130, 0x548090). The fastest answer is the most exact one, so only that counts.
#include <cstdint>

#include "netrace/race_messages.h"

namespace nfsu::netrace {

class SharedClock {
public:
    static constexpr int kEnoughSamples = 8;

    // now: ticks on our own clock.
    void answer(const StatePacket& from_host, const ClockEcho& echo, uint32_t now) {
        const uint32_t away = now - echo.sent;
        if (echo.sent == 0 || echo.sent > now || echo.held > away || echo.sent == last_echo_) return;
        last_echo_ = echo.sent;
        const uint32_t round_trip = away - echo.held;
        newest_ = round_trip;
        if (frozen_) return;
        ++samples_;
        if (samples_ > 1 && round_trip >= round_trip_) return;
        round_trip_ = round_trip;
        offset_ = int64_t{from_host.sent} + round_trip / 2 - now;
    }
    // Once the start is fixed the clock must not move any more: every car would jump.
    void freeze() { frozen_ = true; }
    bool good() const { return samples_ >= kEnoughSamples; }
    uint32_t latency() const { return round_trip_ / 2; }
    // Of the newest answer, also after freeze(): for the performance display.
    uint32_t newest_latency() const { return newest_ / 2; }
    int64_t offset() const { return offset_; }  // ticks to add to our clock

private:
    int samples_ = 0;
    uint32_t last_echo_ = 0;
    uint32_t round_trip_ = 0;
    uint32_t newest_ = 0;
    bool frozen_ = false;
    int64_t offset_ = 0;
};

}  // namespace nfsu::netrace
