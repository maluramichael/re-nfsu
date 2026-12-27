#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

#include "net/lobby_protocol.h"
#include "platform/udp_address.h"
#include "platform/udp_socket.h"

namespace nfsu {

namespace {

constexpr int kMaxDropped = 16;  // useless datagrams in one call, so a flood does not hold it up

// Closes the socket when the constructor fails half way.
class Descriptor {
public:
    explicit Descriptor(int fd) : fd_(fd) {}
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    Descriptor(Descriptor&&) = delete;
    Descriptor& operator=(Descriptor&&) = delete;
    ~Descriptor() {
        if (fd_ >= 0) ::close(fd_);
    }
    int get() const { return fd_; }
    int release() { return std::exchange(fd_, -1); }

private:
    int fd_;
};

[[noreturn]] void fail(const char* what) {
    throw std::runtime_error(std::string("UDP socket: ") + what + ": " + std::strerror(errno));
}

}  // namespace

UdpSocket::UdpSocket(const net::NetAddress& bind_to) {
    Descriptor fd(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (fd.get() < 0) fail("socket");
    const int on = 1;
    if (::setsockopt(fd.get(), SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) != 0) fail("broadcast");
    if (::fcntl(fd.get(), F_SETFL, O_NONBLOCK) != 0) fail("non-blocking");
    if (::fcntl(fd.get(), F_SETFD, FD_CLOEXEC) != 0) fail("close on exec");
    sockaddr_in addr = to_system(bind_to);
    if (::bind(fd.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) fail("bind");
    socklen_t size = sizeof(addr);
    if (::getsockname(fd.get(), reinterpret_cast<sockaddr*>(&addr), &size) != 0) fail("getsockname");
    port_ = ntohs(addr.sin_port);
    socket_ = uintptr_t(fd.release());
}

UdpSocket::~UdpSocket() {
    ::close(int(socket_));
}

void UdpSocket::send(const net::NetAddress& to, const std::vector<uint8_t>& data) {
    const sockaddr_in addr = to_system(to);
    // An error is a lost datagram, the sessions repeat what matters.
    (void)::sendto(int(socket_), data.data(), data.size(), 0, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
}

std::optional<net::Datagram> UdpSocket::receive() {
    std::array<uint8_t, net::kMaxDatagram + 1> buffer{};  // one more to notice longer ones
    for (int tries = 0; tries < kMaxDropped; ++tries) {
        sockaddr_in from{};
        socklen_t size = sizeof(from);
        const ssize_t n =
            ::recvfrom(int(socket_), buffer.data(), buffer.size(), 0, reinterpret_cast<sockaddr*>(&from), &size);
        if (n < 0) {
            // ECONNREFUSED: an earlier datagram found nobody, that says nothing about the next one.
            if (errno == EINTR || errno == ECONNREFUSED) continue;
            return std::nullopt;
        }
        if (size_t(n) > net::kMaxDatagram) continue;
        return net::Datagram{from_system(from), {buffer.data(), buffer.data() + n}};
    }
    return std::nullopt;
}

}  // namespace nfsu
