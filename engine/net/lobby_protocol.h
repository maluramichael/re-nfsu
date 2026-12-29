#pragma once
// Lobby-Protokoll: Wie Host und Spieler den Lobby-Server (lobby_server/) ansprechen (Paket net, docs/module-net.md).
// Eigenes Protokoll, nicht kompatibel mit dem Online-Dienst des Originals (der ist abgeschaltet). Der Server zeigt nur
// an, wer gerade hostet, und vermittelt beim Verbinden die öffentliche Adresse; Spielverkehr läuft nie über ihn.
//
// Ein UDP-Datagramm, höchstens kMaxDatagram Byte, little-endian. Kopf (12 Byte): "NFLB", u16 Version, u8 Typ, u8 0,
// u32 Anfragenummer (kommt in der Antwort zurück). Ohne Windows-Header, damit der Server unter Linux baut.
#include <cstdint>
#include <string>
#include <vector>

#include "net/wire.h"

namespace nfsu::net {

constexpr uint16_t kLobbyVersion = 1;
constexpr uint16_t kDefaultLobbyPort = 26191;
constexpr size_t kMaxDatagram = 1200;
constexpr size_t kLobbyHeaderSize = 12;
constexpr size_t kMaxSessionNameBytes = 32;
constexpr size_t kMaxVersionBytes = 16;  // the version of a game as text, "dev-1234567+"
// List-Anfragen sind mindestens so groß: die Antwort (bis kListPageSize Einträge) ist dann nur wenige Male größer als
// die Anfrage, ein Angreifer mit gefälschtem Absender gewinnt wenig.
constexpr size_t kListRequestBytes = 128;
constexpr size_t kListPageSize = 8;

enum class LobbyMsg : uint8_t {
    Register = 1,    // Host -> Server: Sitzung anmelden oder auffrischen (Lebenszeichen)
    Registered = 2,  // Server -> Host: Kennung, Takt, Adresse, wie der Server sie sieht
    Unregister = 3,  // Host -> Server: Sitzung beendet
    List = 4,        // Spieler -> Server: Liste, Seite n (auf kListRequestBytes aufgefüllt)
    Listing = 5,     // Server -> Spieler: eine Seite der Liste
    Join = 6,        // Spieler -> Server: will Sitzung n beitreten (Vermittlung fürs Lochstanzen)
    JoinInfo = 7,    // Server -> Spieler: Adresse des Hosts
    Introduce = 8,   // Server -> Host: Adresse des Spielers, der Host schickt ihm ein Paket und öffnet so seine NAT
    Refused = 9,     // Server -> Absender: abgelehnt (Grund)
};

enum class LobbyRefuse : uint8_t { Full = 1, PerAddress = 2, Version = 3, BadRequest = 4 };

struct LobbyHeader {
    LobbyMsg type = LobbyMsg::List;
    uint32_t nonce = 0;
};

// Was der Host über seine Sitzung meldet.
struct SessionInfo {
    uint64_t key = 0;  // zufällig je Sitzung, nur Host und Server kennen ihn
    uint8_t players = 1;
    uint8_t max_players = 2;
    uint8_t mode = 0;  // Rennart (game::RaceMode als Zahl)
    uint32_t game_version = 0;
    std::string name;
    // The race has begun: the server shows the game in /hosts, but not to players.
    bool running = false;
    std::string version{};  // as text, empty: a host that sends none; NOLINT(readability-redundant-member-init)
};

struct RegisteredMsg {
    uint32_t id = 0;
    uint16_t refresh_seconds = 10;
    uint32_t seen_ip = 0;  // Adresse des Hosts, wie der Server sie sieht (hinter NAT die öffentliche)
    uint16_t seen_port = 0;
    // The server keeps running games from players. Servers up to 0.6.0 would list them as open.
    bool hides_running = false;
};

struct ListingEntry {
    uint32_t id = 0;
    uint32_t ip = 0;
    uint16_t port = 0;
    uint8_t players = 0;
    uint8_t max_players = 0;
    uint8_t mode = 0;
    uint32_t game_version = 0;
    uint16_t age_seconds = 0;
    std::string name;
    std::string version{};  // NOLINT(readability-redundant-member-init)
};

struct ListingMsg {
    uint16_t page = 0;
    uint16_t pages = 1;
    uint16_t total = 0;
    std::vector<ListingEntry> entries;
};

// Adresse, die Join und Introduce tragen (ip 0: Sitzung unbekannt).
struct AddressMsg {
    uint32_t id = 0;
    uint32_t ip = 0;
    uint16_t port = 0;
};

const char* lobby_msg_name(LobbyMsg type);
const char* lobby_refuse_text(LobbyRefuse reason);

// false bei falscher Kennung, falscher Version oder zu kurzem Paket. Bei falscher Version steht der Kopf trotzdem in
// *version, damit der Server kurz ablehnen kann.
bool read_lobby_header(ByteReader& reader, LobbyHeader* header, uint16_t* version = nullptr);
bool is_lobby_packet(const uint8_t* data, size_t size);

std::vector<uint8_t> encode_register(uint32_t nonce, const SessionInfo& info);
bool decode_register(ByteReader& reader, SessionInfo* info);
std::vector<uint8_t> encode_registered(uint32_t nonce, const RegisteredMsg& msg);
bool decode_registered(ByteReader& reader, RegisteredMsg* msg);
std::vector<uint8_t> encode_unregister(uint32_t nonce, uint64_t key);
std::vector<uint8_t> encode_list(uint32_t nonce, uint16_t page);
std::vector<uint8_t> encode_listing(uint32_t nonce, const ListingMsg& msg);
bool decode_listing(ByteReader& reader, ListingMsg* msg);
std::vector<uint8_t> encode_join(uint32_t nonce, uint32_t id);
std::vector<uint8_t> encode_address_msg(LobbyMsg type, uint32_t nonce, const AddressMsg& msg);
bool decode_address_msg(ByteReader& reader, AddressMsg* msg);
std::vector<uint8_t> encode_refused(uint32_t nonce, LobbyRefuse reason);

}  // namespace nfsu::net
