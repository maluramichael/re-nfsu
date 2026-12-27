# Network: lobby server and games over the network

Two parts, both with our own protocols, not compatible with the original's online service (switched off years ago):

- **Lobby server** (`nfsu-lobby`): shows who hosts and introduces players to each other. It never carries race traffic.
- **Connection between games**: the race itself runs directly between the players, over the internet by IP address or on the LAN.

What is still open: the race over the connection (NFS-6441) and the menu with host list and lobby (NFS-6442). Nothing in the game starts a session yet.

# Games over the network

## Who computes what

Like the original (addresses from `Speed.exe` 1.4, US, read in the disassembly):

- **One player hosts, up to three join.** The host keeps three slots (0x73ddc0 to 0x73de20, 0x20 bytes each), so four players at most. Players are connected only to the host, never to each other.
- **Everyone computes their own car.** A player sends its position to the host (`MSG_U_BI_CARSPAM`), the host passes it on to the others (0x547020). Nobody computes the physics of somebody else's car.
- **The host leads.** It accepts players, gives out the numbers, decides when loading and the race begin (its state 0x735500), and says who has left.
- **Finish and score** of a car come from the player who drives it (`MSG_R_BI_DRIVERFINISH`, 0x5477f0) and are passed on as reliable messages.

What this means for us: the engines do not have to run in step, so a slow computer or a late packet never stops the others. In return a player can cheat with their own car, as in the original.

| Value | Original | Address | Ours |
|---|---|---|---|
| Players | 4 | 0x73ddc0 to 0x73de20 | 4 |
| Port | UDP 3658 | 0x6f1f3c | the same |
| Positions per second | 10 | 0x6f3d8c, used in 0x547c60 | the caller decides (NFS-6441) |
| Sign of life | every 1 s | 0x6b6328 (host), 0x6b631c (player) | the same |
| Partner is lost after | 20 s without a packet | 0x6b632c (host), 0x6b6320 (player) | the same |
| Gives up joining after | 10 s | 0x6b62e8, used in 0x54e141 | the same |

The host numbers itself 0 and the others 1 to 3. The original draws the numbers at random (0x546cb0).

### Notes for the race (NFS-6441)

Message types of the original, number = first byte (names at 0x6bd5b0, handler of the host 0x546e60, of the player 0x547e00). `R` is reliable, `U` is not; `SC` goes from the host to a player, `CS` the other way, `BI` both ways:

| | | | |
|---|---|---|---|
| 0 | R_SC_WELCOME | 8 | R_BI_KEEPALIVE |
| 1 | R_BI_CARDESCRIPTION | 9 | R_CS_CLIENTQUIT |
| 2 | U_BI_CARSPAM | 10 | R_SC_SERVERQUIT |
| 3 | U_CS_CLOCKSYNC | 11 | R_SC_CLIENTLEFT |
| 4 | U_SC_CARSPAMCLOCKSYNC | 12 | R_CS_CSTATECHANGE |
| 5 | U_BI_SCORE | 13 | R_SC_SSTATECHANGE |
| 6 | U_SC_SYNCANIMATION | 14 | R_BI_DATACRC |
| 7 | R_BI_DRIVERFINISH | | |

The host waits in state 1 until every player has reported state 3 (0x546b0a), and in state 4 until every one has reported state 6 (0x546a7d). Two seconds later it sets the start time with a margin for the slowest connection (0x5469aa) and goes to state 6. A position carries the time of its sender, an older one than the last is dropped (0x5470b4).

## Lag and lost packets

- **States** (positions) are sent once and never repeated. They are numbered per player, only the newest counts. Moving the other cars between two states is part of the race (NFS-6441).
- **Messages** (joined, left, finish) arrive exactly once and in order. Each has a number, every packet carries the newest number received without a gap, and what is not confirmed goes out again after 0.2 s. A message that arrives too early waits for the missing one.
- **Queue full** (256 unconfirmed messages): the connection ends with the reason "too slow".
- **Leaving** is sent three times and not confirmed. If all three are lost, the timeout notices.

Tested in memory with 20 % loss, 50 to 130 ms delay, swapped and doubled packets (`net_bad_line`).

## Protocol between games

`engine/net/game_protocol.h`. One UDP datagram per packet, at most 1200 bytes, little-endian. Header (16 bytes): `NFGP`, u16 version (1), u8 type, u8 player, u64 token.

| Type | Packet | Direction | Content after the header |
|---|---|---|---|
| 1 | Discover | anyone, broadcast on the LAN | padded to 128 bytes |
| 2 | Offer | host | u8 players, maximum, race mode, open; u32 game version; name |
| 3 | Join | player to host | u32 game version, name (up to 12 characters), padded to 128 bytes |
| 4 | Welcome | host to player | u64 token of the connection, u8 number of the player |
| 5 | Refused | host | u8 reason |
| 6 | KeepAlive | both | u16 number, u16 confirmed |
| 7 | Reliable | both | u16 number, u16 confirmed, then u8 kind (data, joined, left), u8 player, content |
| 8 | State | both | u16 number of the state, u16 confirmed, game data |
| 9 | Leave | both | u16 0, u16 confirmed, u8 reason |

In types 1 to 5 the token is a random number of the asking game, and the answer repeats it. From type 6 on it is the token from Welcome.

A host refuses with a reason: full, race already running, other protocol version, other game version. The game version is a number the game chooses; both sides must have the same one.

## Protection

Everything received is untrusted:

- Every reader checks length and range. Too short, too long, unknown or out of range: dropped without an answer.
- A connection only listens to packets with its address **and** its 64-bit token.
- A player can only speak for its own car: the host compares the number.
- Limits: 10 packets per second and address for strangers, 100 per player at the host, 200 from the host at a player, 256 packets per frame.
- Answers to strangers are never longer than the question (128 bytes), so a forged sender gains nothing.
- A slot counts only once the player has answered with its token. Without that it is free again after 5 s.

Not protected: the traffic is not encrypted, so someone who can read it can also forge it. Someone who forges senders can keep the free slots busy for as long as they go on.

## LAN and direct IP

- `LanSearch` asks 255.255.255.255:3658 every second and lists the hosts that answer; after 4 s without an answer a host disappears. The system sends the broadcast to one network card only, so with several networks direct IP is the safe way.
- `parse_address` reads `a.b.c.d` or `a.b.c.d:port`. Names are not looked up, IPv6 is not supported.
- A host behind a router needs UDP 3658 forwarded, or the introduction by the lobby server (NFS-6442).

## Use

`GameHost` or `GameClient` (`engine/net/session.h`) get a `UdpSocket` (`engine/platform/udp_socket.h`) and are asked once per frame: `update(now)` reads, sends what is due and returns the events (connected, joined, left, message, state, ended). They have no thread, no clock and no socket of their own, so tests run in memory.

## Files

| Part | Place |
|---|---|
| Packets between games | `engine/net/game_protocol.*` |
| Numbers, repeats, timeouts of one connection | `engine/net/link.*` |
| Session of host and player | `engine/net/session.h`, `game_host.cpp`, `game_client.cpp` |
| Hosts on the LAN | `engine/net/lan_search.*` |
| UDP socket (Winsock 2 on XP, BSD sockets) | `engine/platform/udp_socket*` |
| Tests, one with a second process | `tests/test_game_session.cpp`, `tests/net_peer/` |

# Lobby server

- Only shows who hosts: register, refresh, unregister, fetch the list.
- Introduces: tells the player the public address of the host and the host the one of the player, so the host can open its router with a packet (hole punching).
- **Never** passes on game traffic. A direct connection by IP always stays possible.
- Stores nothing: the list is only in memory. After a restart hosts register again with their next sign of life.

## Protocol of the lobby

`engine/net/lobby_protocol.h`. One UDP datagram per message, at most 1200 bytes, little-endian. Header (12 bytes): `NFLB`, u16 version (1), u8 type, u8 0, u32 request number (comes back in the answer).

| Type | Message | Direction | Content |
|---|---|---|---|
| 1 | Register | host to server | u64 key (random per session), u8 players, u8 maximum, u8 race mode, u32 game version, name (length byte) |
| 2 | Registered | server to host | u32 id, u16 interval in seconds, u32 and u16: address as the server sees it |
| 3 | Unregister | host to server | u64 key |
| 4 | List | player to server | u16 page, padded to 128 bytes |
| 5 | Listing | server to player | u16 page, pages, total, u8 count, per entry id, address, players, race mode, game version, age, name |
| 6 | Join | player to server | u32 id |
| 7 | JoinInfo | server to player | id, address of the host (0 if the session does not exist) |
| 8 | Introduce | server to host | id, address of the player |
| 9 | Refused | server to sender | u8 reason (full, too many per address, version, refused) |

A host registers again every interval (10 s). After 30 s without a sign of life the session leaves the list. Only who knows the key and comes from the same IP may change or remove a session. A page has at most 8 entries.

## Protection of the lobby

- Foreign, too large, broken and incomplete datagrams are dropped silently. Another protocol version gets a short refusal.
- One bucket per IPv4 address (10 requests per second, 30 at once); above that dropped silently, so forged senders cause no answers.
- List requests must be 128 bytes long, so the largest answer is only a few times larger than the request.
- At most 512 sessions, 4 per address. Names are cut to 32 ASCII characters without control characters.
- The log (stdout) shows addresses with the last part hidden.

## Structure of the lobby

| Part | Place |
|---|---|
| Protocol NFLB (`wire.h`, `lobby_protocol.*`) and the adapter `lobby.*` to the shared core (no Windows headers, builds on Linux) | `engine/net/` |
| Shared lobby core: `re/lobby.h` (session table, limits, introduction) and `re/lobby_server.h` (socket loop, options, `-health`, `-help`) | anvil (change it there) |
| Program, Makefile, Dockerfile, check script | `lobby_server/` |
| Test without a socket (register, list, introduce, expiry, protection) | `tests/test_lobby.cpp` |

`lobby_server/main.cpp` only calls `re::lobby::serve<LobbyProtocol>`. The program is built from `engine/net/address.*`, `clean_name.h`, `lobby.*`, `lobby_protocol.*` and `wire.h`; the files of the connection between games are not part of it.

## Settings and operation

Environment variables or command line (the command line wins, `nfsu-lobby -help` shows all), each with a default: `NFSU_LOBBY_BIND` (0.0.0.0), `NFSU_LOBBY_PORT` (26191, UDP), `NFSU_LOBBY_EXPIRY` (30), `NFSU_LOBBY_MAX_SESSIONS`, `NFSU_LOBBY_MAX_PER_ADDRESS`, `NFSU_LOBBY_RATE`, `NFSU_LOBBY_BURST`, `NFSU_LOBBY_STATUS` (seconds between status lines, 0 off), `NFSU_LOBBY_LOG_ADDRESSES` (any value but 0: full addresses). An invalid value ends the program with exit code 2 and names the option.

- The log goes to stdout (`docker logs`), with a status line every 5 minutes.
- Health check: `nfsu-lobby -health` asks its own port and ends with 0 if the list comes (it is in the Dockerfile).
- Image after the template of the game master server (playbook section 40): Alpine (musl) builds static and stripped, the runtime image is the empty base image `game-master-base:1` (`ARG BASE`; without that image `--build-arg BASE=scratch`) plus exactly one file. User 65534; the server's `compose.yaml` limits file system, rights, memory (64 MB), CPU and processes.
- The service `nfsu-lobby` (UDP 26191) is in the shared `compose.yaml` of the game master server (repo `re/game-master-server`, there `games/re-nfsu/game.env` and `deploy.sh`). This repo only delivers source and Dockerfile, the server builds the image itself.
- Without Docker on Linux: `make -C lobby_server`, then `./lobby_server/nfsu-lobby`.
- HTTP port (optional): `NFSU_LOBBY_HTTP=8080` (or `-http [ip:]port`) opens a small TCP port for the server's Compose network only, not to be published: `GET /health` (JSON), `GET /metrics` (Prometheus text, names `gm_lobby_*`), `GET /hosts` (the list without addresses). `LobbyProtocol::describe` (`engine/net/lobby.cpp`) decides which fields a host shows in `/hosts`: name, race mode, players, maximum; never address, port or key (test `lobby_describes_hosts_without_addresses`).
- Check a running server: `uv run --no-project python -I lobby_server/probe.py <host> [port]` (registers a session, reads the list, asks for an introduction, unregisters).

No credentials in the repository.

The address of the lobby server becomes a setting of the game with NFS-6442.
