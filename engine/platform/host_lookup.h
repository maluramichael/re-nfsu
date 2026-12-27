#pragma once
// Address of a host name. The system may take seconds for it, so it is asked in a thread of its own.
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace nfsu {

class HostLookup {
public:
    explicit HostLookup(const std::string& name);
    bool done() const { return answer_->done; }
    // IPv4 in host byte order, empty while it is not done or if there is no such host.
    std::optional<uint32_t> ip() const { return done() ? answer_->ip : std::nullopt; }

private:
    struct Answer {
        std::atomic<bool> done{false};
        std::optional<uint32_t> ip;  // written before done
    };
    std::shared_ptr<Answer> answer_;  // shared with the thread, which may outlive this
};

// Waits for the answer of the system (host_lookup_win32.cpp, host_lookup_posix.cpp).
[[nodiscard]] std::optional<uint32_t> look_up_host(const std::string& name);

}  // namespace nfsu
