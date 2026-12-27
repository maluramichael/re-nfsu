#pragma once
// A line with delay and loss on purpose, around the real one (switch -net-line). Only what goes out is touched, so with
// the switch in both games a packet takes that long in both directions.
#include <deque>
#include <optional>
#include <vector>

#include "core/xorshift.h"
#include "net/transport.h"

namespace nfsu::netrace {

struct LineQuality {
    double delay = 0;  // s for one way
    double loss = 0;   // 0..1
};

class BadLine final : public net::DatagramTransport {
public:
    // line must live longer.
    BadLine(net::DatagramTransport& line, const LineQuality& quality, uint32_t seed)
        : line_(line), quality_(quality), seed_(seed) {}

    // Once per frame, sends what has waited long enough.
    void update(double now) {
        now_ = now;
        for (; !waiting_.empty() && waiting_.front().due <= now; waiting_.pop_front())
            line_.send(waiting_.front().to, waiting_.front().data);
    }
    void send(const net::NetAddress& to, const std::vector<uint8_t>& data) override {
        if (xorshift_next(seed_) / 4294967296.0 >= quality_.loss) waiting_.push_back({now_ + quality_.delay, to, data});
    }
    [[nodiscard]] std::optional<net::Datagram> receive() override { return line_.receive(); }

private:
    struct Waiting {
        double due = 0;
        net::NetAddress to;
        std::vector<uint8_t> data;
    };
    net::DatagramTransport& line_;
    LineQuality quality_;
    uint32_t seed_;
    double now_ = 0;
    std::deque<Waiting> waiting_;
};

}  // namespace nfsu::netrace
