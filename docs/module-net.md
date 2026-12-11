# Paket net und Lobby-Server (Karte 3781)

Im Spiel gibt es noch kein Netzspiel (Online-Menü abgeblendet, Karte 3517). Dieses Paket baut schon den Teil, der unabhängig davon steht: den **Lobby-Server**, der später den abgeschalteten Online-Dienst des Originals ersetzt. Das Protokoll ist unser eigenes und nicht mit dem Original kompatibel.

## Aufgabe des Servers

- Zeigt nur an, wer gerade hostet: anmelden, auffrischen, abmelden, Liste abholen.
- Vermittelt beim Verbinden: meldet dem Spieler die öffentliche Adresse des Hosts und dem Host die des Spielers (Lochstanzen: der Host schickt dem Spieler ein Paket und öffnet so seine NAT-Zuordnung).
- Leitet **nie** Spielverkehr weiter, kein Relay, kein Tunnel. Das Rennen läuft direkt zwischen den Spielern per IP; die direkte Verbindung per IP bleibt immer möglich.
- Speichert nichts: die Liste liegt nur im Speicher, ein Neustart leert sie, die Hosts melden sich beim nächsten Lebenszeichen wieder an.

## Protokoll (`engine/net/lobby_protocol.h`)

Ein UDP-Datagramm je Nachricht, höchstens 1200 Byte, little-endian. Kopf (12 Byte): `NFLB`, u16 Version (1), u8 Typ, u8 0, u32 Anfragenummer (kommt in der Antwort zurück).

| Typ | Nachricht | Richtung | Inhalt |
|---|---|---|---|
| 1 | Register | Host an Server | u64 Schlüssel (zufällig je Sitzung), u8 Spieler, u8 höchstens, u8 Rennart, u32 Spielstand, Name (Längenbyte) |
| 2 | Registered | Server an Host | u32 Kennung, u16 Takt in Sekunden, u32 und u16: Adresse, wie der Server sie sieht |
| 3 | Unregister | Host an Server | u64 Schlüssel |
| 4 | List | Spieler an Server | u16 Seite, aufgefüllt auf 128 Byte |
| 5 | Listing | Server an Spieler | u16 Seite, Seiten, Summe, u8 Anzahl, je Eintrag Kennung, Adresse, Spieler, Rennart, Spielstand, Alter, Name |
| 6 | Join | Spieler an Server | u32 Kennung |
| 7 | JoinInfo | Server an Spieler | Kennung, Adresse des Hosts (0, wenn es die Sitzung nicht gibt) |
| 8 | Introduce | Server an Host | Kennung, Adresse des Spielers |
| 9 | Refused | Server an Absender | u8 Grund (voll, zu viele je Adresse, Version, abgelehnt) |

Ein Host meldet sich alle `Takt` Sekunden (10) mit Register wieder an; nach 30 s ohne Lebenszeichen fällt die Sitzung aus der Liste. Eine Sitzung ändern oder abmelden darf nur, wer ihren Schlüssel kennt und von derselben IP kommt. Eine Seite der Liste hat höchstens 8 Einträge.

## Schutz

- Fremde, zu große, kaputte und unvollständige Datagramme werden still verworfen. Eine andere Protokollversion bekommt eine kurze Ablehnung.
- Je IPv4-Adresse ein Eimer (10 Anfragen je Sekunde, 30 auf einmal); darüber still verworfen, damit gefälschte Absender keine Antworten erzeugen.
- List-Anfragen müssen 128 Byte groß sein, die größte Antwort ist dadurch nur wenige Male größer als die Anfrage (keine Verstärkung).
- Höchstens 512 Sitzungen, 4 je Adresse. Namen werden auf 32 ASCII-Zeichen ohne Steuerzeichen gekürzt.
- Im Protokoll (stdout) stehen Adressen mit unkenntlich gemachtem letzten Teil.

## Aufbau im Repository

| Teil | Ort |
|---|---|
| Protokoll NFLB (`wire.h`, `lobby_protocol.*`) und der Adapter `lobby.*` auf den gemeinsamen Kern (ohne Windows-Header, baut unter Linux) | `engine/net/` |
| Gemeinsamer Lobby-Kern: `re/lobby.h` (Sitzungstabelle, Limits, Vermittlung) und `re/lobby_server.h` (Socket-Schleife, Optionen, `-health`, `-help`) | anvil (Änderungen dort) |
| Programm, Makefile, Dockerfile, Prüfskript | `lobby_server/` |
| Test ohne Socket (Anmelden, Liste, Vermitteln, Ablauf, Schutz) | `tests/test_lobby.cpp` |

Die Sitzungstabelle, die Grenzen und die Socket-Schleife liefert der gemeinsame Lobby-Kern aus anvil (Playbook Abschnitt 40, Karte 3813), ein Template über das Protokoll des Spiels. `engine/net/lobby.*` ist der Adapter (`LobbyProtocol`: Pakete lesen und schreiben, Name säubern) und die Aliase `LobbyRegistry`, `LobbyConfig` usw. Der Test `tests/test_lobby.cpp` prüft die Logik ohne Socket; `lobby_server/main.cpp` ruft nur `re::lobby::serve<LobbyProtocol>`. Die Pakete blieben bei der Umstellung unverändert.

## Einstellungen und Betrieb

Umgebungsvariablen oder Kommandozeile (die Kommandozeile geht vor, `nfsu-lobby -help` zeigt alles), jede mit Vorgabe: `NFSU_LOBBY_BIND` (0.0.0.0), `NFSU_LOBBY_PORT` (26191, UDP), `NFSU_LOBBY_EXPIRY` (30), `NFSU_LOBBY_MAX_SESSIONS`, `NFSU_LOBBY_MAX_PER_ADDRESS`, `NFSU_LOBBY_RATE`, `NFSU_LOBBY_BURST`, `NFSU_LOBBY_STATUS` (Sekunden zwischen Statuszeilen, 0 aus), `NFSU_LOBBY_LOG_ADDRESSES` (jeder Wert außer 0: Adressen ungekürzt). Ein ungültiger Wert beendet das Programm mit Exitcode 2 und nennt die Option.

- Protokoll geht nach stdout (`docker logs`), alle 5 min eine Statuszeile.
- Health-Check: `nfsu-lobby -health` fragt den eigenen Port und endet mit 0, wenn die Liste kommt (steht im Dockerfile).
- Image nach der Vorlage des Game-Master-Servers (Playbook Abschnitt 40): Alpine (musl) baut statisch und gestrippt (`-Os`, `--gc-sections`), das Laufzeit-Image ist das leere Base-Image `game-master-base:1` (`ARG BASE`, allein ohne das Image: `--build-arg BASE=scratch`) plus genau eine Datei. Benutzer 65534; Dateisystem schreibgeschützt, Rechte, Speicher (64 MB), CPU und Prozesse begrenzt die `compose.yaml` des Servers.
- Betrieb: Der Dienst `nfsu-lobby` (Image `nfsu-lobby`, UDP 26191) steht in der gemeinsamen `compose.yaml` des Game-Master-Servers (Repo `re/game-master-server`, dort `games/re-nfsu/game.env` und `deploy.sh`). Das Repo des Spiels liefert nur Quelltext und Dockerfile; der Server baut das Image selbst. Neu ausrollen: `deploy.sh re-nfsu <dieses Repo>` im Repo des Servers.
- Quelltext auf dem Server unter `/srv/re-nfsu/src` (`engine/net`, `lobby_server`, `CMakeLists.txt`, `.dockerignore`), Firewall UDP 26191 offen.
- Ohne Docker unter Linux: `make -C lobby_server`, dann `./lobby_server/nfsu-lobby`. Hilfe: `nfsu-lobby -help`.
- HTTP-Port (optional, aus dem Lobby-Kern): `NFSU_LOBBY_HTTP=8080` (oder `-http [ip:]port`) öffnet zusätzlich einen kleinen TCP-Port nur für das Compose-Netz des Servers, nicht zum Veröffentlichen: `GET /health` (JSON mit Programm, Version `nflb-1`, Sitzungen, Laufzeit), `GET /metrics` (Prometheus-Text, Namen `gm_lobby_*`), `GET /hosts` (die Liste ohne Adressen). Welche Felder ein Host in `/hosts` zeigt, bestimmt `LobbyProtocol::describe` (`engine/net/lobby.cpp`): Name, Rennart, Spieler, höchstens; nie Adresse, Port oder Schlüssel (Test `lobby_describes_hosts_without_addresses`). Die Statuszeile im Protokoll bleibt unverändert.
- Prüfen gegen einen laufenden Server: `uv run --no-project python -I lobby_server/probe.py <rechner> [port]` (meldet eine Sitzung an, liest die Liste, lässt vermitteln, meldet ab).

Keine Zugangsdaten im Repository: Zugang zum Server und sein Name stehen nur in den lokalen Notizen.

## Spiel

Die Adresse des Lobby-Servers wird eine Einstellung des Spiels (Standard der neue Server, daneben die direkte Verbindung per IP), sobald das Netzspiel gebaut wird (Karte 3517). Bis dahin ist nichts im Spiel verdrahtet.
