#include "net/lobby.h"

#include <algorithm>

namespace nfsu::net {

std::string ip_string(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) +
           "." + std::to_string(ip & 255);
}

std::string address_string(const NetAddress& addr) {
    return ip_string(addr.ip) + ":" + std::to_string(addr.port);
}

namespace {

// Kürzt auf kMaxSessionNameBytes und wirft Steuerzeichen und Bytes ab 0x80 weg (die Liste wird ohne weitere Prüfung
// angezeigt).
std::string clean_name(const std::string& raw) {
    std::string out;
    for (const char c : raw) {
        const auto b = static_cast<unsigned char>(c);
        if (b >= 0x20 && b < 0x7f) out.push_back(c);
        if (out.size() >= kMaxSessionNameBytes) break;
    }
    return out;
}

Datagram make_datagram(const NetAddress& to, std::vector<uint8_t> data) {
    Datagram d;
    d.addr = to;
    d.data = std::move(data);
    return d;
}

}  // namespace

bool RateLimiter::allow(uint32_t ip, double now) {
    auto it = buckets_.find(ip);
    if (it == buckets_.end()) {
        if (buckets_.size() >= max_) {
            prune(now);
            if (buckets_.size() >= max_) return false;  // Tabelle voll: neue Adressen warten
        }
        Bucket fresh;
        fresh.tokens = burst_;
        fresh.last = now;
        it = buckets_.emplace(ip, fresh).first;
    }
    Bucket& b = it->second;
    b.tokens = (std::min)(burst_, b.tokens + (now - b.last) * rate_);
    b.last = now;
    if (b.tokens < 1.0) return false;
    b.tokens -= 1.0;
    return true;
}

void RateLimiter::prune(double now) {
    for (auto it = buckets_.begin(); it != buckets_.end();) {
        if (it->second.tokens + (now - it->second.last) * rate_ >= burst_)
            it = buckets_.erase(it);
        else
            ++it;
    }
}

LobbyRegistry::LobbyRegistry(const LobbyConfig& cfg)
    : cfg_(cfg), limiter_(cfg.rate_per_second, cfg.rate_burst, cfg.max_tracked_addresses) {}

LobbySession* LobbyRegistry::find_key(uint64_t key) {
    for (LobbySession& s : sessions_)
        if (s.info.key == key) return &s;
    return nullptr;
}

void LobbyRegistry::refuse(const NetAddress& to, uint32_t nonce, LobbyRefuse reason, std::vector<Datagram>* out) {
    ++stats_.refused;
    out->push_back(make_datagram(to, encode_refused(nonce, reason)));
}

void LobbyRegistry::handle(const Datagram& in, double now, std::vector<Datagram>* out) {
    const NetAddress& from = in.addr;
    const size_t size = in.data.size();
    ++stats_.requests;
    if (!from.valid() || size > kMaxDatagram || !is_lobby_packet(in.data.data(), size)) {
        ++stats_.malformed;
        return;
    }
    if (!limiter_.allow(from.ip, now)) {
        ++stats_.rate_limited;
        return;
    }
    Request req{from, 0, ByteReader(in.data.data(), size), size, now};
    LobbyHeader header;
    uint16_t version = 0;
    if (!read_lobby_header(req.reader, &header, &version)) {
        ++stats_.malformed;
        if (version != kLobbyVersion) refuse(from, 0, LobbyRefuse::Version, out);  // kürzer als jede Anfrage
        return;
    }
    req.nonce = header.nonce;
    switch (header.type) {
        case LobbyMsg::Register:
            on_register(req, out);
            return;
        case LobbyMsg::Unregister:
            on_unregister(req);
            return;
        case LobbyMsg::List:
            on_list(req, out);
            return;
        case LobbyMsg::Join:
            on_join(req, out);
            return;
        default:
            ++stats_.malformed;
            return;  // Antworten und Unbekanntes kommen nicht von Clients
    }
}

void LobbyRegistry::on_register(Request& req, std::vector<Datagram>* out) {
    const NetAddress& from = req.from;
    const uint32_t nonce = req.nonce;
    const double now = req.now;
    SessionInfo info;
    if (!decode_register(req.reader, &info)) {
        ++stats_.malformed;
        return;
    }
    LobbySession* s = find_key(info.key);
    if (s && s->host.ip != from.ip) {
        refuse(from, nonce, LobbyRefuse::BadRequest, out);
        return;
    }
    if (!s) {
        const auto same = size_t(std::count_if(sessions_.begin(), sessions_.end(),
                                               [&](const LobbySession& o) { return o.host.ip == from.ip; }));
        if (same >= cfg_.max_per_address || sessions_.size() >= cfg_.max_sessions) {
            refuse(from, nonce, same >= cfg_.max_per_address ? LobbyRefuse::PerAddress : LobbyRefuse::Full, out);
            return;
        }
        LobbySession fresh;
        fresh.id = next_id_++;
        if (next_id_ == 0) next_id_ = 1;
        fresh.created = now;
        sessions_.push_back(fresh);
        s = &sessions_.back();
        ++stats_.registered;
    } else {
        ++stats_.refreshed;
    }
    info.name = clean_name(info.name);
    if (info.name.empty()) info.name = "NFSU";
    s->info = info;
    s->host = from;  // Adresse, wie der Server sie sieht (hinter NAT die öffentliche)
    s->last_seen = now;
    RegisteredMsg reply;
    reply.id = s->id;
    reply.refresh_seconds = cfg_.refresh_seconds;
    reply.seen_ip = from.ip;
    reply.seen_port = from.port;
    out->push_back(make_datagram(from, encode_registered(nonce, reply)));
}

void LobbyRegistry::on_unregister(Request& req) {
    const NetAddress& from = req.from;
    const uint64_t key = req.reader.u64();
    if (!req.reader.ok()) {
        ++stats_.malformed;
        return;
    }
    const auto it = std::find_if(sessions_.begin(), sessions_.end(),
                                 [&](const LobbySession& s) { return s.info.key == key && s.host.ip == from.ip; });
    if (it == sessions_.end()) return;
    sessions_.erase(it);
    ++stats_.unregistered;
}

void LobbyRegistry::on_list(Request& req, std::vector<Datagram>* out) {
    const uint16_t page = req.reader.u16();
    if (!req.reader.ok() || req.size < kListRequestBytes) {
        ++stats_.malformed;
        return;
    }
    ++stats_.lists;
    ListingMsg msg;
    const size_t total = sessions_.size();
    msg.total = uint16_t((std::min)(total, size_t(65535)));
    msg.pages = uint16_t((std::max)(size_t(1), (total + kListPageSize - 1) / kListPageSize));
    msg.page = page;
    const size_t first = size_t(page) * kListPageSize;
    for (size_t i = first; i < total && i < first + kListPageSize; ++i) {
        const LobbySession& s = sessions_[i];
        ListingEntry e;
        e.id = s.id;
        e.ip = s.host.ip;
        e.port = s.host.port;
        e.players = s.info.players;
        e.max_players = s.info.max_players;
        e.mode = s.info.mode;
        e.game_version = s.info.game_version;
        const double age = req.now - s.created;
        e.age_seconds = uint16_t(age < 0 ? 0 : (age > 65535 ? 65535 : age));
        e.name = s.info.name;
        msg.entries.push_back(std::move(e));
    }
    out->push_back(make_datagram(req.from, encode_listing(req.nonce, msg)));
}

void LobbyRegistry::on_join(Request& req, std::vector<Datagram>* out) {
    const NetAddress& from = req.from;
    const uint32_t nonce = req.nonce;
    AddressMsg want;
    want.id = req.reader.u32();
    if (!req.reader.ok()) {
        ++stats_.malformed;
        return;
    }
    ++stats_.joins;
    const auto it =
        std::find_if(sessions_.begin(), sessions_.end(), [&](const LobbySession& s) { return s.id == want.id; });
    AddressMsg host_address = want;
    if (it != sessions_.end()) {
        host_address.ip = it->host.ip;
        host_address.port = it->host.port;
    }
    out->push_back(make_datagram(from, encode_address_msg(LobbyMsg::JoinInfo, nonce, host_address)));
    if (it == sessions_.end()) return;
    // Der Host schickt dem Spieler daraufhin ein Paket und öffnet so seine NAT-Zuordnung (Lochstanzen).
    AddressMsg player = want;
    player.ip = from.ip;
    player.port = from.port;
    out->push_back(make_datagram(it->host, encode_address_msg(LobbyMsg::Introduce, 0, player)));
}

void LobbyRegistry::expire(double now) {
    const size_t before = sessions_.size();
    sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                   [&](const LobbySession& s) { return now - s.last_seen > cfg_.expiry; }),
                    sessions_.end());
    stats_.expired += before - sessions_.size();
    limiter_.prune(now);
}

}  // namespace nfsu::net
