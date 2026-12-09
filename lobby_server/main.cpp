// nfsu-lobby: Lobby-Server für re-nfsu (docs/module-net.md). Hosts melden ihre Sitzungen an und frischen sie alle
// 10 s auf, Spieler fragen die Liste ab und lassen sich beim Beitreten vermitteln (Lochstanzen). Die ganze Logik steckt
// in engine/net/lobby.cpp; dies ist nur die Schleife um einen UDP-Socket. Der Server leitet nie Spielverkehr weiter.
// Baut unter Linux ohne Fremdbibliotheken (Makefile, Dockerfile) und unter Windows mit dem Projekt.
//
// Einstellungen nur über Umgebungsvariablen (Container), jede mit Vorgabe:
//   NFSU_LOBBY_BIND=0.0.0.0  NFSU_LOBBY_PORT=26191  NFSU_LOBBY_EXPIRY=30  NFSU_LOBBY_MAX_SESSIONS=512
//   NFSU_LOBBY_MAX_PER_ADDRESS=4  NFSU_LOBBY_RATE=10  NFSU_LOBBY_BURST=30  NFSU_LOBBY_STATUS=300 (Sekunden, 0 aus)
//   NFSU_LOBBY_LOG_ADDRESSES=1  Adressen im Protokoll ungekürzt (sonst letzter Teil unkenntlich)
// Aufruf:  nfsu-lobby            Server (Protokoll nach stdout)
//          nfsu-lobby -health    fragt den Server auf localhost und endet mit 0, wenn er die Liste beantwortet
//          nfsu-lobby -help      zeigt Aufruf und Einstellungen
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "net/lobby.h"
#include "net/lobby_protocol.h"

#ifdef _WIN32
// _WINSOCK_DEPRECATED_NO_WARNINGS setzt die oberste CMakeLists.txt (inet_addr, das es auch unter XP gibt).
#include <winsock2.h>
using SocketHandle = SOCKET;
constexpr SocketHandle kBadSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kBadSocket = -1;
#endif

using namespace nfsu::net;

namespace {

volatile std::sig_atomic_t g_stop = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Signalbehandler

void on_signal(int) {
    g_stop = 1;
}

double clock_seconds() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

void log_line(const std::string& msg) {
    char stamp[32];
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    std::printf("%s %s\n", stamp, msg.c_str());
    std::fflush(stdout);
}

std::string env_text(const char* name, const std::string& fallback) {
    const char* v = std::getenv(name);
    return v && *v ? v : fallback;
}

double env_number(const char* name, double fallback) {
    const char* v = std::getenv(name);
    if (!v || !*v) return fallback;
    char* end = nullptr;
    const double n = std::strtod(v, &end);
    return end && *end == 0 && n >= 0 ? n : fallback;
}

// Letzter Teil unkenntlich: genug, um Hosts im Protokoll zu unterscheiden, ohne Adressen zu sammeln.
std::string show(const NetAddress& addr, bool full) {
    if (full) return address_string(addr);
    const std::string ip = ip_string(addr.ip & 0xffffff00u);
    return ip.substr(0, ip.rfind('.')) + ".x:" + std::to_string(addr.port);
}

class UdpSocket {
public:
    UdpSocket() = default;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&&) = delete;
    UdpSocket& operator=(UdpSocket&&) = delete;
    ~UdpSocket() { close_socket(); }

    bool open(const std::string& bind_ip, uint16_t port) {
#ifdef _WIN32
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
#endif
        sock_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock_ == kBadSocket) return false;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        // inet_addr statt inet_pton: das gibt es auch unter XP.
        a.sin_addr.s_addr = inet_addr(bind_ip.c_str());
        if (a.sin_addr.s_addr == INADDR_NONE) return false;
        return ::bind(sock_, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0;
    }

    // Wartet höchstens ms auf ein Datagramm; false bei Zeitablauf.
    bool receive(NetAddress* from, std::vector<uint8_t>* data, int ms) const {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(sock_, &set);
        timeval wait{ms / 1000, (ms % 1000) * 1000};  // NOLINT(misc-const-correctness): select darf ihn ändern
        if (::select(int(sock_) + 1, &set, nullptr, nullptr, &wait) <= 0) return false;
        uint8_t buffer[2048];
        sockaddr_in a{};
#ifdef _WIN32
        int len = sizeof(a);
#else
        socklen_t len = sizeof(a);
#endif
        const auto n = ::recvfrom(sock_, reinterpret_cast<char*>(buffer), sizeof(buffer), 0,
                                  reinterpret_cast<sockaddr*>(&a), &len);
        if (n < 0) return false;
        from->ip = ntohl(a.sin_addr.s_addr);
        from->port = ntohs(a.sin_port);
        data->assign(buffer, buffer + n);
        return true;
    }

    void send(const NetAddress& to, const std::vector<uint8_t>& data) const {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(to.port);
        a.sin_addr.s_addr = htonl(to.ip);
        ::sendto(sock_, reinterpret_cast<const char*>(data.data()), int(data.size()), 0,
                 reinterpret_cast<const sockaddr*>(&a), sizeof(a));
    }

private:
    void close_socket() {
        if (sock_ == kBadSocket) return;
#ifdef _WIN32
        ::closesocket(sock_);
        WSACleanup();
#else
        ::close(sock_);
#endif
        sock_ = kBadSocket;
    }
    SocketHandle sock_ = kBadSocket;
};

LobbyConfig read_config() {
    LobbyConfig cfg;
    cfg.expiry = env_number("NFSU_LOBBY_EXPIRY", cfg.expiry);
    cfg.max_sessions = size_t(env_number("NFSU_LOBBY_MAX_SESSIONS", double(cfg.max_sessions)));
    cfg.max_per_address = size_t(env_number("NFSU_LOBBY_MAX_PER_ADDRESS", double(cfg.max_per_address)));
    cfg.rate_per_second = env_number("NFSU_LOBBY_RATE", cfg.rate_per_second);
    cfg.rate_burst = env_number("NFSU_LOBBY_BURST", cfg.rate_burst);
    return cfg;
}

uint16_t read_port() {
    const double p = env_number("NFSU_LOBBY_PORT", kDefaultLobbyPort);
    return p >= 1 && p <= 65535 ? uint16_t(p) : kDefaultLobbyPort;
}

// Health-Check des Containers: List an den eigenen Port, Listing zurück.
int health(uint16_t port) {
    UdpSocket sock;
    if (!sock.open("127.0.0.1", 0)) return 1;
    sock.send({0x7f000001u, port}, encode_list(1, 0));
    NetAddress from;
    std::vector<uint8_t> data;
    if (!sock.receive(&from, &data, 2000)) return 1;
    ByteReader reader(data.data(), data.size());
    LobbyHeader header;
    return read_lobby_header(reader, &header) && header.type == LobbyMsg::Listing ? 0 : 1;
}

int help() {
    std::printf(
        "nfsu-lobby: Lobby-Server fuer re-nfsu (zeigt, wer hostet, und vermittelt; kein Spielverkehr)\n"
        "  nfsu-lobby           Server starten (Protokoll nach stdout)\n"
        "  nfsu-lobby -health   fragt den Server auf localhost, Exit 0 = gesund\n"
        "Einstellungen (Umgebungsvariablen, in Klammern die Vorgabe):\n"
        "  NFSU_LOBBY_BIND (0.0.0.0)  NFSU_LOBBY_PORT (26191)  NFSU_LOBBY_EXPIRY (30)\n"
        "  NFSU_LOBBY_MAX_SESSIONS (512)  NFSU_LOBBY_MAX_PER_ADDRESS (4)\n"
        "  NFSU_LOBBY_RATE (10)  NFSU_LOBBY_BURST (30)  NFSU_LOBBY_STATUS (300, 0 aus)\n"
        "  NFSU_LOBBY_LOG_ADDRESSES (0, 1 = Adressen ungekuerzt)\n");
    return 0;
}

int serve() {
    const uint16_t port = read_port();
    const std::string bind_ip = env_text("NFSU_LOBBY_BIND", "0.0.0.0");
    const bool full_addresses = env_text("NFSU_LOBBY_LOG_ADDRESSES", "0") == "1";
    const double status_seconds = env_number("NFSU_LOBBY_STATUS", 300);
    UdpSocket sock;
    if (!sock.open(bind_ip, port)) {
        log_line("Socket " + bind_ip + ":" + std::to_string(port) + " lässt sich nicht öffnen");
        return 1;
    }
    LobbyRegistry registry(read_config());
    log_line("nfsu-lobby lauscht auf " + bind_ip + ":" + std::to_string(port) + " (Protokoll " +
             std::to_string(kLobbyVersion) + ", Ablauf " + std::to_string(int(registry.config().expiry)) + " s)");

    double next_expire = 0;
    double next_status = status_seconds;
    std::vector<Datagram> out;
    Datagram in;
    while (!g_stop) {
        const double now = clock_seconds();
        if (sock.receive(&in.addr, &in.data, 1000)) {
            out.clear();
            const size_t sessions_before = registry.sessions().size();
            registry.handle(in, clock_seconds(), &out);
            for (const Datagram& d : out) sock.send(d.addr, d.data);
            if (registry.sessions().size() != sessions_before)
                log_line(std::string(registry.sessions().size() > sessions_before ? "Sitzung neu von "
                                                                                  : "Sitzung weg von ") +
                         show(in.addr, full_addresses) + ", jetzt " + std::to_string(registry.sessions().size()));
        }
        if (now >= next_expire) {
            const uint64_t before = registry.stats().expired;
            registry.expire(now);
            if (registry.stats().expired != before)
                log_line(std::to_string(registry.stats().expired - before) + " Sitzung(en) abgelaufen, jetzt " +
                         std::to_string(registry.sessions().size()));
            next_expire = now + 1;
        }
        if (status_seconds > 0 && now >= next_status) {
            const LobbyStats& s = registry.stats();
            log_line("Stand: " + std::to_string(registry.sessions().size()) + " Sitzungen, " +
                     std::to_string(s.requests) + " Anfragen, " + std::to_string(s.lists) + " Listen, " +
                     std::to_string(s.joins) + " Beitritte, " + std::to_string(s.rate_limited) + " gebremst, " +
                     std::to_string(s.malformed) + " verworfen");
            next_status = now + status_seconds;
        }
    }
    log_line("beendet");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "-health") == 0) return health(read_port());
    if (argc > 1 && (std::strcmp(argv[1], "-help") == 0 || std::strcmp(argv[1], "--help") == 0)) return help();
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    return serve();
}
