#pragma once
// Logik des Lobby-Servers ohne Netz (Paket net): Sitzungen anmelden und auffrischen, Ablauf nach Zeit, Liste in Seiten,
// Vermittlung beim Beitreten, Schutz gegen Missbrauch. handle() bekommt ein Datagramm mit Absender und liefert die
// Antworten; so prüft tests/test_lobby.cpp alles ohne Socket, und lobby_server/main.cpp ist nur die Schleife um einen
// UDP-Socket. Der Server hält nichts außer der Liste im Speicher und leitet nie Spielverkehr weiter.
//
// Schutz:
//   - Datagramme über kMaxDatagram, ohne Kennung oder mit kaputtem Inhalt werden still verworfen.
//   - Anfragen je IPv4-Adresse mit Eimer-Verfahren begrenzt; darüber wird still verworfen (keine Antwort an womöglich
//     gefälschte Absender).
//   - Höchstens max_sessions Sitzungen insgesamt und max_per_address je Adresse; Namen auf kMaxSessionNameBytes
//     gekürzt und von Steuerzeichen befreit.
//   - Eine Sitzung ändern oder abmelden darf nur, wer ihren Schlüssel kennt und von derselben Adresse kommt.
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "net/lobby_protocol.h"

namespace nfsu::net {

struct NetAddress {
    uint32_t ip = 0;  // IPv4, Host-Byte-Reihenfolge
    uint16_t port = 0;
    bool valid() const { return ip != 0 && port != 0; }
};

struct Datagram {
    NetAddress addr;
    std::vector<uint8_t> data;
};

// a.b.c.d und a.b.c.d:port.
std::string ip_string(uint32_t ip);
std::string address_string(const NetAddress& addr);

struct LobbyConfig {
    double expiry = 30.0;            // Sekunden ohne Lebenszeichen, dann fällt die Sitzung aus der Liste
    uint16_t refresh_seconds = 10;   // Takt der Lebenszeichen, den der Server den Hosts nennt
    size_t max_sessions = 512;
    size_t max_per_address = 4;
    double rate_per_second = 10;
    double rate_burst = 30;
    size_t max_tracked_addresses = 16384;
};

struct LobbySession {
    uint32_t id = 0;
    NetAddress host;
    SessionInfo info;
    double created = 0;
    double last_seen = 0;
};

struct LobbyStats {
    uint64_t requests = 0;
    uint64_t rate_limited = 0;
    uint64_t malformed = 0;
    uint64_t registered = 0;
    uint64_t refreshed = 0;
    uint64_t unregistered = 0;
    uint64_t expired = 0;
    uint64_t lists = 0;
    uint64_t joins = 0;
    uint64_t refused = 0;
};

// Eimer je Adresse: rate Marken je Sekunde, höchstens burst; jede Anfrage kostet eine.
class RateLimiter {
public:
    RateLimiter(double rate, double burst, size_t max_entries) : rate_(rate), burst_(burst), max_(max_entries) {}
    bool allow(uint32_t ip, double now);
    // Vergisst Adressen, deren Eimer wieder voll ist.
    void prune(double now);
    size_t size() const { return buckets_.size(); }

private:
    struct Bucket {
        double tokens = 0;
        double last = 0;
    };
    double rate_;
    double burst_;
    size_t max_;
    std::unordered_map<uint32_t, Bucket> buckets_;
};

class LobbyRegistry {
public:
    explicit LobbyRegistry(const LobbyConfig& cfg = LobbyConfig());

    // Ein Datagramm (addr ist der Absender); Antworten an out.
    void handle(const Datagram& in, double now, std::vector<Datagram>* out);
    // Abgelaufene Sitzungen und volle Eimer vergessen (etwa jede Sekunde aufrufen).
    void expire(double now);

    const std::vector<LobbySession>& sessions() const { return sessions_; }
    const LobbyStats& stats() const { return stats_; }
    const LobbyConfig& config() const { return cfg_; }
    size_t tracked_addresses() const { return limiter_.size(); }

private:
    // Eine geprüfte Anfrage: Absender, Anfragenummer, Leser hinter dem Kopf, Größe des Datagramms, Zeit.
    struct Request {
        NetAddress from;
        uint32_t nonce = 0;
        ByteReader reader;
        size_t size = 0;
        double now = 0;
    };
    void on_register(Request& req, std::vector<Datagram>* out);
    void on_unregister(Request& req);
    void on_list(Request& req, std::vector<Datagram>* out);
    void on_join(Request& req, std::vector<Datagram>* out);
    void refuse(const NetAddress& to, uint32_t nonce, LobbyRefuse reason, std::vector<Datagram>* out);
    LobbySession* find_key(uint64_t key);

    LobbyConfig cfg_;
    RateLimiter limiter_;
    std::vector<LobbySession> sessions_;
    uint32_t next_id_ = 1;
    LobbyStats stats_;
};

}  // namespace nfsu::net
