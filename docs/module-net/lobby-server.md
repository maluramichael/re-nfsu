# Network: lobby server and games over the network: lobby server

Part of [module-net.md](../module-net.md).

# Lobby server

- Only shows who hosts: register, refresh, unregister, fetch the list.
- Introduces: tells the player the public address of the host and the host the one of the player, so the host can open its router with a packet (hole punching).
- **Never** passes on game traffic. A direct connection by IP always stays possible.
- Stores nothing: the list is only in memory. After a restart hosts register again with their next sign of life.

## Protocol of the lobby

`engine/net/lobby_protocol.h`. One UDP datagram per message, at most 1200 bytes, little-endian. Header (12 bytes): `NFLB`, u16 version (1), u8 type, u8 0, u32 request number (comes back in the answer).

| Type | Message | Direction | Content |
|---|---|---|---|
| 1 | Register | host to server | u64 key (random per session), u8 players, u8 maximum, u8 race mode, u32 game version, name (length byte), then u8 1 during a race or 0, then the version as text (0.6.0 ends after the name) |
| 2 | Registered | server to host | u32 id, u16 interval in seconds, u32 and u16: address as the server sees it, one byte 1 if the server hides running races |
| 3 | Unregister | host to server | u64 key |
| 4 | List | player to server | u16 page, padded to 128 bytes |
| 5 | Listing | server to player | u16 page, pages, total, u8 count, per entry id, address, players, race mode, game version, age, name; after all entries one version text per entry |
| 6 | Join | player to server | u32 id |
| 7 | JoinInfo | server to player | id, address of the host (0 if the session does not exist) |
| 8 | Introduce | server to host | id, address of the player |
| 9 | Refused | server to sender | u8 reason (full, too many per address, version, refused) |

A host registers again every interval (10 s). After 30 s without a sign of life the session leaves the list. Only who knows the key and comes from the same IP may change or remove a session. A page has at most 8 entries.

**Running races:** the host stays registered from the waiting room until the result is final or it leaves, with the current number of players. A running race is in `/hosts` (`"running":1`) but in no Listing, so nobody can join it; `total` of the Listing still counts it. These additions are appended bytes, so the version stays 1. A host of 0.6.0 sends no byte and counts as waiting. A server of 0.6.0 sends none either: then the host unregisters at the start, as 0.6.0 did.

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
- HTTP port (optional): `NFSU_LOBBY_HTTP=8080` (or `-http [ip:]port`) opens a small TCP port for the server's Compose network only, not to be published: `GET /health` (JSON), `GET /metrics` (Prometheus text, names `gm_lobby_*`), `GET /hosts` (the list without addresses). `LobbyProtocol::describe` (`engine/net/lobby.cpp`) decides which fields a host shows in `/hosts`: name, race mode, players, maximum, running; never address, port or key (test `lobby_describes_hosts_without_addresses`).
- Check a running server: `uv run --no-project python -I lobby_server/probe.py <host> [port]` (registers a session, reads the list, asks for an introduction, unregisters).

No credentials in the repository.
