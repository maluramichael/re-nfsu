// Lobby-Server ohne Socket: Anmelden, Auffrischen, Liste in Seiten, Vermittlung, Ablauf und Schutz
// (engine/net/lobby.h). Der Server ist nur die Schleife um LobbyRegistry (lobby_server/main.cpp), deshalb prüft das
// hier seine ganze Logik.
#include <string>
#include <vector>

#include "check.h"
#include "net/lobby.h"

using namespace nfsu;
using namespace nfsu::net;
using nfsu::test::check;

namespace {

constexpr uint32_t kHostIp = (203u << 24) | (0u << 16) | (113u << 8) | 7u;
constexpr uint32_t kPlayerIp = (198u << 24) | (51u << 16) | (100u << 8) | 9u;

struct Lobby {
    LobbyRegistry registry;
    double now = 100;

    explicit Lobby(const LobbyConfig& cfg = LobbyConfig()) : registry(cfg) {}

    std::vector<Datagram> send(const NetAddress& from, const std::vector<uint8_t>& packet) {
        std::vector<Datagram> out;
        Datagram in;
        in.addr = from;
        in.data = packet;
        registry.handle(in, now, &out);
        return out;
    }
};

SessionInfo make_info(uint64_t key, const std::string& name = "Nacht in der Stadt") {
    SessionInfo info;
    info.key = key;
    info.players = 1;
    info.max_players = 4;
    info.mode = 2;
    info.game_version = 7;
    info.name = name;
    return info;
}

// Antwort lesen: Typ prüfen, Leser hinter dem Kopf zurückgeben.
bool open(const Datagram& d, LobbyMsg want, uint32_t nonce, ByteReader* body) {
    ByteReader r(d.data.data(), d.data.size());
    LobbyHeader h;
    if (!read_lobby_header(r, &h) || h.type != want || h.nonce != nonce) return false;
    *body = r;
    return true;
}

ListingMsg list_page(Lobby& lobby, uint16_t page) {
    const NetAddress player{kPlayerIp, 40000};
    const auto out = lobby.send(player, encode_list(5, page));
    ListingMsg msg;
    ByteReader body(nullptr, 0);
    if (out.size() != 1 || !open(out[0], LobbyMsg::Listing, 5, &body) || !decode_listing(body, &msg))
        msg.total = 0xffff;
    return msg;
}

}  // namespace

NFSU_TEST(lobby_register_list_join) {
    Lobby lobby;
    const NetAddress host{kHostIp, 26190};
    const NetAddress player{kPlayerIp, 40000};

    auto out = lobby.send(host, encode_register(11, make_info(1)));
    ByteReader body(nullptr, 0);
    RegisteredMsg reg;
    check(out.size() == 1 && out[0].addr.ip == kHostIp && open(out[0], LobbyMsg::Registered, 11, &body) &&
              decode_registered(body, &reg),
          "Register wird mit Registered beantwortet");
    check(reg.id == 1 && reg.seen_ip == kHostIp && reg.seen_port == 26190 && reg.refresh_seconds == 10,
          "Registered nennt Kennung, gesehene Adresse und Takt");

    ListingMsg listing = list_page(lobby, 0);
    check(listing.total == 1 && listing.pages == 1 && listing.entries.size() == 1, "die Liste zeigt eine Sitzung");
    if (listing.entries.empty()) return;
    const ListingEntry& e = listing.entries[0];
    check(e.id == reg.id && e.ip == kHostIp && e.port == 26190 && e.players == 1 && e.max_players == 4 && e.mode == 2 &&
              e.game_version == 7 && e.name == "Nacht in der Stadt",
          "Eintrag mit Adresse, Spielern, Rennart und Name");

    out = lobby.send(player, encode_join(21, reg.id));
    AddressMsg info;
    AddressMsg intro;
    check(out.size() == 2 && out[0].addr.ip == kPlayerIp && open(out[0], LobbyMsg::JoinInfo, 21, &body) &&
              decode_address_msg(body, &info) && info.id == reg.id && info.ip == kHostIp && info.port == 26190,
          "Join: der Spieler bekommt die Adresse des Hosts");
    check(out.size() == 2 && out[1].addr.ip == kHostIp && out[1].addr.port == 26190 &&
              open(out[1], LobbyMsg::Introduce, 0, &body) && decode_address_msg(body, &intro) &&
              intro.ip == kPlayerIp && intro.port == 40000,
          "Join: der Host bekommt die Adresse des Spielers (Lochstanzen)");

    out = lobby.send(player, encode_join(22, 999));
    check(out.size() == 1 && open(out[0], LobbyMsg::JoinInfo, 22, &body) && decode_address_msg(body, &info) &&
              info.ip == 0,
          "Join auf eine unbekannte Sitzung: Adresse 0, nichts an einen Host");
}

NFSU_TEST(lobby_refresh_expire_unregister) {
    Lobby lobby;
    const NetAddress host{kHostIp, 26190};
    lobby.send(host, encode_register(1, make_info(1)));
    lobby.now += 20;
    auto out = lobby.send(host, encode_register(2, make_info(1, "neuer Name")));
    ByteReader body(nullptr, 0);
    RegisteredMsg reg;
    check(out.size() == 1 && open(out[0], LobbyMsg::Registered, 2, &body) && decode_registered(body, &reg) &&
              reg.id == 1 && lobby.registry.sessions().size() == 1,
          "Auffrischen behält Kennung und Sitzung");
    check(lobby.registry.sessions()[0].info.name == "neuer Name", "Auffrischen ändert den Namen");
    lobby.now += 20;
    lobby.registry.expire(lobby.now);
    check(lobby.registry.sessions().size() == 1, "20 s nach dem Lebenszeichen ist die Sitzung noch da");
    lobby.now += 20;
    lobby.registry.expire(lobby.now);
    check(lobby.registry.sessions().empty() && lobby.registry.stats().expired == 1,
          "nach 40 s ohne Lebenszeichen fällt sie aus der Liste");

    lobby.send(host, encode_register(3, make_info(5)));
    lobby.send({kPlayerIp, 26190}, encode_unregister(4, 5));
    check(lobby.registry.sessions().size() == 1, "Abmelden von einer fremden Adresse zählt nicht");
    lobby.send(host, encode_unregister(4, 6));
    check(lobby.registry.sessions().size() == 1, "Abmelden mit falschem Schlüssel zählt nicht");
    lobby.send(host, encode_unregister(4, 5));
    check(lobby.registry.sessions().empty(), "Abmelden mit Schlüssel und Adresse entfernt die Sitzung");
}

NFSU_TEST(lobby_pages_and_limits) {
    LobbyConfig cfg;
    cfg.max_per_address = 100;
    cfg.max_sessions = 20;
    cfg.rate_burst = 1000;
    Lobby lobby(cfg);
    for (uint32_t i = 0; i < 20; ++i) lobby.send({kHostIp + i, 26190}, encode_register(i, make_info(i + 1)));
    check(lobby.registry.sessions().size() == 20, "20 Sitzungen von 20 Adressen");
    auto out = lobby.send({kHostIp + 50, 26190}, encode_register(99, make_info(77)));
    ByteReader body(nullptr, 0);
    check(out.size() == 1 && open(out[0], LobbyMsg::Refused, 99, &body) && body.u8() == uint8_t(LobbyRefuse::Full),
          "volle Lobby lehnt mit Full ab");

    const ListingMsg p0 = list_page(lobby, 0);
    const ListingMsg p2 = list_page(lobby, 2);
    const ListingMsg p3 = list_page(lobby, 3);
    check(p0.pages == 3 && p0.total == 20 && p0.entries.size() == kListPageSize, "Seite 0: 8 von 20, 3 Seiten");
    check(p2.entries.size() == 4 && p3.entries.empty() && p3.total == 20, "Seite 2 hat den Rest, Seite 3 ist leer");

    const NetAddress player{kPlayerIp, 40000};
    std::vector<uint8_t> small = encode_list(1, 0);
    small.resize(kListRequestBytes - 1);
    out = lobby.send(player, small);
    check(out.empty(), "zu kleine List-Anfrage bleibt ohne Antwort (Verstärkung)");

    LobbyConfig per;
    per.max_per_address = 2;
    Lobby few(per);
    const NetAddress host{kHostIp, 26190};
    few.send(host, encode_register(1, make_info(1)));
    few.send(host, encode_register(2, make_info(2)));
    out = few.send(host, encode_register(3, make_info(3)));
    check(few.registry.sessions().size() == 2 && out.size() == 1 && open(out[0], LobbyMsg::Refused, 3, &body) &&
              body.u8() == uint8_t(LobbyRefuse::PerAddress),
          "höchstens max_per_address Sitzungen je Adresse");
    out = few.send({kHostIp, 26191}, encode_register(4, make_info(1)));
    check(few.registry.sessions().size() == 2, "den Schlüssel einer Sitzung ändert nur ihre Adresse");
    out = few.send({kPlayerIp, 26190}, encode_register(4, make_info(1)));
    check(out.size() == 1 && open(out[0], LobbyMsg::Refused, 4, &body) && body.u8() == uint8_t(LobbyRefuse::BadRequest),
          "fremde Adresse mit bekanntem Schlüssel: BadRequest");
}

NFSU_TEST(lobby_rejects_garbage_and_floods) {
    Lobby lobby;
    const NetAddress host{kHostIp, 26190};
    const std::vector<uint8_t> noise(40, 0xab);
    check(lobby.send(host, noise).empty() && lobby.registry.stats().malformed == 1, "fremdes Datagramm wird verworfen");
    check(lobby.send({0, 0}, encode_register(1, make_info(1))).empty(), "ungültiger Absender wird verworfen");
    check(lobby.send(host, std::vector<uint8_t>(kMaxDatagram + 1, 'N')).empty(), "zu großes Datagramm wird verworfen");

    std::vector<uint8_t> cut = encode_register(1, make_info(1));
    cut.resize(cut.size() - 6);
    check(lobby.send(host, cut).empty() && lobby.registry.sessions().empty(),
          "abgeschnittenes Register legt nichts an");

    std::vector<uint8_t> old = encode_register(1, make_info(1));
    old[4] = 9;  // Protokollversion
    auto out = lobby.send(host, old);
    ByteReader body(nullptr, 0);
    check(out.size() == 1 && open(out[0], LobbyMsg::Refused, 0, &body) && body.u8() == uint8_t(LobbyRefuse::Version) &&
              out[0].data.size() < old.size(),
          "andere Protokollversion: kurze Ablehnung");

    out = lobby.send(host, encode_registered(1, RegisteredMsg()));
    check(out.empty(), "Antworttypen von Clients werden verworfen");

    LobbyConfig cfg;
    cfg.rate_burst = 5;
    cfg.rate_per_second = 1;
    Lobby limited(cfg);
    size_t answered = 0;
    for (int i = 0; i < 50; ++i) answered += limited.send({kPlayerIp, 40000}, encode_list(1, 0)).size();
    check(answered == 5 && limited.registry.stats().rate_limited == 45,
          "50 Anfragen auf einmal: 5 beantwortet, 45 still");
    limited.now += 3;
    check(limited.send({kPlayerIp, 40000}, encode_list(1, 0)).size() == 1, "nach ein paar Sekunden wieder frei");
    check(limited.send({kPlayerIp + 1, 40000}, encode_list(1, 0)).size() == 1,
          "eine andere Adresse hat ihren eigenen Eimer");
}

NFSU_TEST(lobby_names_and_wire) {
    Lobby lobby;
    const NetAddress host{kHostIp, 26190};
    lobby.send(host, encode_register(1, make_info(1, std::string("A\x01") + "B\xc3\xa4" + std::string(60, 'x'))));
    const std::string name = lobby.registry.sessions().empty() ? "" : lobby.registry.sessions()[0].info.name;
    check(name.size() == kMaxSessionNameBytes && name.substr(0, 3) == "ABx",
          "Name: Steuerzeichen und Nicht-ASCII weg, auf 32 gekürzt");
    lobby.send({kHostIp, 26191}, encode_register(2, make_info(2, "\x01\x02")));
    check(lobby.registry.sessions().size() == 2 && lobby.registry.sessions()[1].info.name == "NFSU",
          "leerer Name wird NFSU");

    ListingMsg in;
    in.page = 1;
    in.pages = 3;
    in.total = 17;
    ListingEntry e;
    e.id = 4;
    e.ip = kHostIp;
    e.port = 26190;
    e.players = 2;
    e.max_players = 6;
    e.mode = 3;
    e.game_version = 0x01020304;
    e.age_seconds = 65000;
    e.name = "Drag";
    in.entries.push_back(e);
    const auto bytes = encode_listing(8, in);
    ByteReader r(bytes.data(), bytes.size());
    LobbyHeader h;
    ListingMsg back;
    check(read_lobby_header(r, &h) && h.type == LobbyMsg::Listing && h.nonce == 8 && decode_listing(r, &back) &&
              back.page == 1 && back.pages == 3 && back.total == 17 && back.entries.size() == 1 &&
              back.entries[0].game_version == 0x01020304 && back.entries[0].age_seconds == 65000 &&
              back.entries[0].name == "Drag",
          "Liste übersteht Kodieren und Dekodieren");
    ByteReader cut(bytes.data(), bytes.size() - 2);
    ListingMsg partial;
    read_lobby_header(cut, &h);
    check(!decode_listing(cut, &partial), "abgeschnittene Liste wird als kaputt erkannt");
    check(address_string({kHostIp, 26190}) == "203.0.113.7:26190", "Adresse als Text");
}

// 0.6.0 is out: what a new game or server appends must come after all it knows.
NFSU_TEST(lobby_version_text_old_and_new) {
    SessionInfo info = make_info(7, "Drag");
    const std::vector<uint8_t> old = encode_register(1, info);
    info.version = "0.7.0";
    const std::vector<uint8_t> packet = encode_register(1, info);
    check(packet.size() > old.size() && std::equal(old.begin(), old.end(), packet.begin()), "Register: appended");
    const auto read_register = [](const std::vector<uint8_t>& bytes) {
        ByteReader reader(bytes.data(), bytes.size());
        LobbyHeader header;
        SessionInfo out;
        check(read_lobby_header(reader, &header) && decode_register(reader, &out), "Register is read");
        return out;
    };
    check(read_register(old).version.empty() && read_register(old).name == "Drag", "a host of 0.6.0 sends no text");
    check(read_register(packet).version == "0.7.0", "a new one does");

    ListingMsg in;
    in.entries.resize(2);
    in.entries[0].name = "Old";
    in.entries[1].name = "New";
    const std::vector<uint8_t> old_listing = encode_listing(2, in);
    in.entries[1].version = "0.7.0";
    const std::vector<uint8_t> listing = encode_listing(2, in);
    check(std::equal(old_listing.begin(), old_listing.end(), listing.begin()), "Listing: after all entries");
    const auto read_list = [](const std::vector<uint8_t>& bytes) {
        ByteReader reader(bytes.data(), bytes.size());
        LobbyHeader header;
        ListingMsg out;
        check(read_lobby_header(reader, &header) && decode_listing(reader, &out), "Listing is read");
        return out;
    };
    const ListingMsg back = read_list(listing);
    check(back.entries[0].version.empty() && back.entries[1].version == "0.7.0", "each game its own text");
    check(read_list(old_listing).entries[1].version.empty(), "a server of 0.6.0 sends none");
}

NFSU_TEST(lobby_describes_hosts_without_addresses) {
    SessionInfo info = make_info(7, "Drift am Hafen");
    info.players = 2;
    info.max_players = 6;
    info.mode = 3;
    std::vector<re::lobby::HostField> fields;
    LobbyProtocol::describe(info, &fields);
    auto find = [&](const char* name) -> const re::lobby::HostField* {
        for (const re::lobby::HostField& f : fields)
            if (f.name == name) return &f;
        return nullptr;
    };
    check(find("name") && find("name")->text == "Drift am Hafen" && !find("name")->is_number, "Name als Text");
    check(find("mode") && find("mode")->number == 3 && find("players") && find("players")->number == 2 &&
              find("max_players") && find("max_players")->number == 6,
          "Rennart und Spielerzahl als Zahl");
    check(find("running") && find("running")->number == 0, "waiting");
    check(fields.size() == 5 && !find("ip") && !find("port") && !find("key"),
          "keine Adresse, kein Port und kein Schlüssel in /hosts");
}

// The packets of 0.6.0, byte for byte: an old host at this server, and the waiting room of a new host at an old one.
NFSU_TEST(lobby_packets_of_0_6_0) {
    const std::vector<uint8_t> old_register = {'N', 'F', 'L', 'B', 1, 0,   1,   0,   9,  0, 0, 0,  // header
                                               1,   0,   0,   0,   0, 0,   0,   0,                 // key
                                               1,   4,   2,                                 // players, maximum, mode
                                               7,   0,   0,   0,   4, 'B', 'o', 's', 's'};  // game version, name
    check(encode_register(9, make_info(1, "Boss")) == old_register, "the waiting room is the old packet");

    Lobby lobby;
    const NetAddress host{kHostIp, 26190};
    check(lobby.send(host, old_register).size() == 1 && lobby.registry.sessions().size() == 1 &&
              !lobby.registry.sessions()[0].info.running,
          "an old host is listed as waiting");
    check(list_page(lobby, 0).entries.size() == 1, "players see it");

    SessionInfo running = make_info(1, "Boss");
    running.running = true;
    const std::vector<uint8_t> packet = encode_register(10, running);
    check(packet.size() == old_register.size() + 1 && packet.back() == 1, "a running race is one byte more");
    lobby.send(host, packet);
    check(lobby.registry.sessions().size() == 1 && list_page(lobby, 0).entries.empty(), "and no player sees it");

    // Registered of 0.6.0 ends after the port: read as a server that would list running games.
    RegisteredMsg msg;
    msg.hides_running = true;
    const std::vector<uint8_t> answer = encode_registered(1, RegisteredMsg());
    check(answer.size() == kLobbyHeaderSize + 12, "Registered of 0.6.0");
    ByteReader body(answer.data() + kLobbyHeaderSize, answer.size() - kLobbyHeaderSize);
    check(decode_registered(body, &msg) && !msg.hides_running, "without the flag");
}
