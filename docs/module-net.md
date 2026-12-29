# Network: lobby server and games over the network

Two parts, both with our own protocols, not compatible with the original's online service (switched off years ago):

- **Lobby server** (`nfsu-lobby`): shows who hosts and introduces players to each other. It never carries race traffic.
- **Connection between games**: the race itself runs directly between the players, over the internet by IP address or on the LAN.

A race starts from [the menu](#the-menu) or from the command line, see [The race](#the-race).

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
| Positions per second | 10 | 0x6f3d8c, used in 0x547c60 | the same (`NetGame`) |
| Sign of life | every 1 s | 0x6b6328 (host), 0x6b631c (player) | the same |
| Partner is lost after | 20 s without a packet | 0x6b632c (host), 0x6b6320 (player) | the same |
| Gives up joining after | 10 s | 0x6b62e8, used in 0x54e141 | the same |

The host numbers itself 0 and the others 1 to 3. The original draws the numbers at random (0x546cb0).

### Messages of the original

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

## The menu

PLAY ONLINE uses the original packages. The online service of the original had accounts, chat, friends and rankings; we have none of that, so these parts of the pages stay hidden.

| Page | Package | What it does |
|---|---|---|
| Menu | `MU_OnlineMenu.fng` | Create Game, Join Game, SELECT CAR ([with three more cars](frontend/autowahl.md)), JOIN IP ADDRESS; shows the own reputation |
| Modes | `MU_OnlineGameModeSelect.fng` | circuit, sprint, drag, drift, lap knockout |
| Games | `MU_OnlineGameRoom.fng` | hosts of the LAN first, then those of the lobby server: name, mode, connection, players |
| Room | `MU_Online4PlayerGameDialogueBox.fng` | who is there with reputation, car and latency; the host chooses track and laps and starts |

- **Create Game** opens the port 3658 (or `-net-port`), answers on the LAN and registers at the lobby server, later if the name of the server is still being looked up. A start needs a second player.
- **Join Game** asks the LAN and the lobby server at the same time. A game that both know is shown once, as LAN. Games of another version are listed too, in red, with their version in the column VERSION ("other version" for a host that sends no text); choosing one opens a window that names both versions, nothing is sent to the host. The own version stands at the bottom of the page and behind the mode in the room. If the server does not answer, the page says so with the text of the original, and the LAN still works.
- **JOIN IP ADDRESS** takes `a.b.c.d` or `a.b.c.d:port`, typed in the row.
- **Windows** (no connection, full, already started, host gone, the version note) are `MU_Online_OK_Dialog.fng`, as in the original (Speed.exe 1.4, 0x4ee3a0, the text object is filled at 0x4ee4f0). The package gives the text a maximum width, so long texts wrap.
- After the race the menu comes back.

**The lobby server is a setting:** `lobby = <host>[:port]` in `nfsu.ini`, `-lobby` on the command line, "Lobby server" in the launcher. `none` asks no server. Hidden runs ask none unless `-lobby` is given, and look for LAN games on this computer only.

Assumptions: every track is open online, the limits of the latency bars are ours, "MODE" as the title of a column and "JOIN IP ADDRESS" are our texts, a mode name wider than our column is squeezed, and which script lights which row is read from the names in the packages.

## Online reputation

The rule of the original needs no server, only the reputation and the place of every player (`Speed.exe` 1.4, 0x438b60, called from 0x43d8c0, sum of the others 0x43da30). `engine/game/online_reputation.*` has it, the player tells the own reputation with the car.

- **The winner** gets a tenth of what the others have together, at most 10,000, times a factor for the laps. Only who reached the finish wins points.
- **The others** lose by their place, but only if somebody else has finished.
- The value stays between 100 and 99,999,999. It is part of the profile (`onlinereputation` in the save) and booked when the player leaves the results, which have a page for it (0x497aaf to 0x497b58); in drag it is on the page with the own statistics.
- **Magazines** `MAGAZINE_TASK_13` to `16` come at 500, 1,000, 2,500 and 5,000 points (0x51b720, called from 0x4aba58).

Different from the original: the bonus for 19 of the tracks (+0.1 to +0.4 on the factor) is missing, because its table is only in the program. Assumptions: a new profile starts at 100, and who leaves during the race keeps the points. Every game books its own points, so a player can cheat with them.

## The race

`engine/netrace` drives a `RaceSimulation` over a session. Circuit, sprint, knockout, drag and drift work, for two to four players.

```
nfsu -net-host 2 -track 1001 -event circuit -laps 2 -car RX7
nfsu -net-join 192.0.2.16 -car CIVIC
```

### Common start

1. Every player tells the host the car (model, paint, rims, parts, upgrade levels). When the wanted number is there, the host closes the game, sends all cars and the plan (track, mode, laps, seed), and everybody loads.
2. Meanwhile the clocks are compared: every state packet carries the time of its sender, the host sends the time of a player's last packet back together with how long he held it. Half of the rest is the latency, as in the original (0x547130, 0x548090). The original corrects its clock after five differences in one direction; we take the fastest of at least eight answers, and the clock stands still once the start is fixed.
3. When all have loaded, the host names the start: now + 2 s (0x6ccc00) + 0.25 s (0x6cc90c) + four times the longest latency (0x6cce00), set in 0x5469aa. Every game begins its countdown at that moment. In the tests the games start less than 0.02 s apart.

A game that was held up catches up with the clock. Nobody can pause the race: in the pause menu it goes on without input. There is no slow motion, and Restart only closes the menu.

The start places go by the number of the player. In drag they are dealt with the seed of the host, as 0x4b4610 does.

### The other cars

Ten times a second (0x6f3d8c) every game sends its own car: place, speed, direction, spin, wheel speeds, engine speed, gear, nitrous, pedals and steering, like the original (written in 0x4373d0), plus lap, progress and drift points. The receiver puts it into the car and drives it forward by the age of the packet (0x4375e0).

- **In between** the car drives on with the last inputs. After 4 s without a packet they are let go (0x6b79b4, 0x437fa0).
- **Differences** to what was on the screen wear off by 10 % per step (0x6b79b8, 0x438030). Above 10 m the car jumps (our own limit), for example when its owner was put back on the road.
- **Contacts** are computed in every game for itself. After a push above 1.0 (0x700a58) new packets of that car are ignored for 1.05 times the latency, at most 1 s (0x6b79bc, 0x6b79c4), because its owner does not know of the push yet.
- **Damage** in drag, laps and resets of a car are decided only by the game that drives it.

With 100 ms delay and 2 % loss the car of the host is on average 0.1 to 0.5 m away from its place in the other game.

The original moves the other cars with its simpler physics (MellowMover 0x4740d0), ours use the full one.

### Laps, places, result

A player reports every lap and the finish with the time of their own race (`MSG_R_BI_DRIVERFINISH` in the original, sent only by the game that drives the car, 0x43be30). The host sorts by these times, so a slow line costs no place, and sends the table to all after every change. Until the table is complete, places can still change. Every game shows the table of the host, so the results are the same.

- **Drift** goes by points. The board has the players and no computer opponents (0x43de90, 0x43e0d3).
- **Knockout:** the slowest of every lap is out. The host waits until the lap report of a driver has arrived or his car was seen later without the lap. There are as many laps as players less one, our own rule: offline there are always four cars.
- **Checked by the host:** a finish needs all laps before it, and it counts once. The original checks laps and time in the same place (0x43be30).

### Somebody leaves

- **A player:** his car blinks and disappears, he is last with "Disconnected" (0x49d5b0, state 10). Who leaves after the finish keeps the place.
- **The host:** the race is over for everybody who was not at the finish yet, except for the own car. Every game drives its race to the end alone and gives the places itself.

### Assumptions

No traffic and no computer opponents, because every game would compute them differently. The over-car switch has no effect.

### Messages of the race

`engine/netrace/race_messages.h`. Reliable, first byte = kind:

| Kind | Direction | Content |
|---|---|---|
| 1 CarDescription | player to host | car, paint, rims, levels, parts, online reputation |
| 2 Entrant | host to all | number, name, car of a player |
| 3 RacePlan | host to all | track, laps, mode, direction, knockout, sprint, difficulty, seed |
| 4 Loaded | player to host | |
| 5 StartSignal | host to all | time on the clock of the host |
| 6 LapReport | player to host | lap, time since GO |
| 7 FinishReport | player to host | how it ended, time, best lap, points, top speed, shifts |
| 8 RaceTable | host to all | the same per player with the place, and whether it is complete |
| 9 TableSeen | player to host | so the host knows when he can go |
| 10 RoomPlan | host to all | what the host has chosen so far, before the start |

The state packet has the times for the clock and, while the race runs, the car. Times are in ticks of 0.00025 s, the clock of the original. Every number has a range; a packet with a value outside or not a number is dropped. Names of cars and parts take letters, digits and underscores only.

## Lag and lost packets

- **States** (positions) are sent once and never repeated. They are numbered per player, only the newest counts. How the other cars move between two states: [The other cars](#the-other-cars).
- **Messages** (joined, left, finish) arrive exactly once and in order. Each has a number, every packet carries the newest number received without a gap, and what is not confirmed goes out again after 0.2 s. A message that arrives too early waits for the missing one.
- **Queue full** (256 unconfirmed messages): the connection ends with the reason "too slow".
- **Leaving** is sent three times and not confirmed. If all three are lost, the timeout notices.

Tested in memory with 20 % loss, 50 to 130 ms delay, swapped and doubled packets (`net_bad_line`).

The latency a player reports in its states is the best one until the start signal (it decides how long the start waits) and the newest one during the race, for the [performance display](module-menu.md#performance-display).

## Protocol between games

`engine/net/game_protocol.h`. One UDP datagram per packet, at most 1200 bytes, little-endian. Header (16 bytes): `NFGP`, u16 version (1), u8 type, u8 player, u64 token.

| Type | Packet | Direction | Content after the header |
|---|---|---|---|
| 1 | Discover | anyone, broadcast on the LAN | u8 1: the answer may carry the version as text; padded to 128 bytes |
| 2 | Offer | host | u8 players, maximum, race mode, open; u32 game version; name; the version as text if the Discover asked for it |
| 3 | Join | player to host | u32 game version, name (up to 12 characters), padded to 128 bytes |
| 4 | Welcome | host to player | u64 token of the connection, u8 number of the player |
| 5 | Refused | host | u8 reason |
| 6 | KeepAlive | both | u16 number, u16 confirmed |
| 7 | Reliable | both | u16 number, u16 confirmed, then u8 kind (data, joined, left), u8 player, content |
| 8 | State | both | u16 number of the state, u16 confirmed, game data |
| 9 | Leave | both | u16 0, u16 confirmed, u8 reason |

In types 1 to 5 the token is a random number of the asking game, and the answer repeats it. From type 6 on it is the token from Welcome.

A host refuses with a reason: full, race already running, other protocol version, other game version. The game version is a number the game chooses; both sides must have the same one.

**The version as text** is what `cmake/Version.cmake` says at configure time: the value of `-DNFSU_VERSION` (release, workflow), else the tag without `v`, else `dev-<commit>`, with a `+` for uncommitted changes of the code. `cmake -P cmake/Version.cmake` prints it. 0.6.0 sends zeros in its Discover and refuses an Offer with anything after the name, so the text goes only to a game that asks for it.

## Protection

Everything received is untrusted:

- Every reader checks length and range. Too short, too long, unknown or out of range: dropped without an answer.
- A connection only listens to packets with its address **and** its 64-bit token.
- A player can only speak for its own car: the host compares the number. Plan, start and table are taken from the host only.
- Limits: 10 packets per second and address for strangers, 100 per player at the host, 200 from the host at a player, 256 packets per frame.
- Answers to strangers are never longer than the question (128 bytes), so a forged sender gains nothing.
- A slot counts only once the player has answered with its token. Without that it is free again after 5 s.

Not protected: the traffic is not encrypted, so someone who can read it can also forge it. Someone who forges senders can keep the free slots busy for as long as they go on.

## Match report

**We do this only to find problems**, for example races that break off, high ping or a version that fails. After a network race the **host** may send one anonymous record to the lobby server. Off unless the player ticks it in the launcher (`match_report = 1` in `nfsu.ini`, `-match-report on`). The record, the wire format and the sender are [anvil](https://github.com/maluramichael/anvil/blob/master/docs/match-report.md); what each field helps to find is listed there.

```
game: nfsu
game version: 0.6.0
mode: circuit
players: 4
duration: 7 min
average ping: 45 ms
worst ping (95 %): 90 ms
lost packets: 1 %
ended: finished
system: Windows
report format: 1
```

| Field | How the host fills it (`engine/netrace/match_log.*`) |
|---|---|
| mode | `circuit`, `sprint`, `knockout`, `drag` or `drift` |
| players | when the host announces the race |
| duration | from the start signal |
| ping | the round trip to every player, once a second |
| lost packets | states that never reached the host, while all players were there |
| ended | `finished`: the result is final. `host left`: the host went before that. `connection lost`: a player was silent for 20 s or could not keep up |

- Only the host of a game that uses a lobby server sends, over UDP to that server. Nothing goes out with `lobby = none`, from a game started with `-net-host`, and from split screen or races alone.
- Nothing goes out either in runs without a player (`-background`, `-shot`, `-quit`, autopilot, `-autodrive`, `-net-line`), except to a lobby server on this computer, which is how the tests see it.
- The sender tries three times and then drops the record. Nothing is stored for later, and nothing waits. The full readable record goes to `nfsu.log`.
- The server sees the sender's address, as with every packet. It does not store it, log it or link it with the record. It only counts records, and anybody can send one, so the numbers can be faked.

## LAN and direct IP

- `LanSearch` asks 255.255.255.255:3658 every second and lists the hosts that answer; after 4 s without an answer a host disappears. The system sends the broadcast to one network card only, so with several networks direct IP is the safe way.
- `parse_address` reads `a.b.c.d` or `a.b.c.d:port`. Names are not looked up, IPv6 is not supported.
- A host behind a router needs UDP 3658 forwarded, or the introduction by the lobby server.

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
| Messages of the race and their checks | `engine/netrace/race_messages.*`, `field_codec.h` |
| Joining, common clock, start | `engine/netrace/net_game.*`, `shared_clock.h` |
| Places | `engine/netrace/race_referee.*` |
| One race over the network | `engine/netrace/net_race.*`, `engine/game/race_simulation_remote.cpp`, `remote_car.*`, `engine/physics/vehicle_motion.*` |
| Switches, waiting for players | `app/net_play.*`, `app/race_net.cpp` |
| Pages of PLAY ONLINE | `engine/frontend/online_screens.*`, `online_flow.cpp` |
| Between the pages and the network | `app/online_play.*`, `app/net_line.h` |
| The game's side of the lobby server | `engine/netrace/lobby_client.*`, `engine/platform/host_lookup*` |
| Reputation | `engine/game/online_reputation.*` |
| Bad line on purpose | `engine/netrace/bad_line.h` |
| Match report: what the host collects | `engine/netrace/match_log.*`, `tests/test_match_report.cpp` |
| Tests of the connection, one with a second process | `tests/test_game_session.cpp`, `tests/net_peer/` |
| Tests of the race, one with the whole program twice | `tests/test_race_messages.cpp`, `tests/test_net_race.cpp`, `tests/test_net_race_posix.cpp` |
| Tests of the menu, one with two whole programs and a lobby server in the test | `tests/test_online_menu.cpp`, `tests/test_lobby_client.cpp`, `tests/test_online_reputation.cpp`, `tests/test_online_play_posix.cpp` |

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
