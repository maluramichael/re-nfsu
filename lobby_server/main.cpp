// nfsu-lobby: Lobby-Server für re-nfsu (docs/module-net.md). Hosts melden ihre Sitzungen an und frischen sie alle
// 10 s auf, Spieler fragen die Liste ab und lassen sich beim Beitreten vermitteln (Lochstanzen). Die Schleife um den
// UDP-Socket, die Optionen und die Sitzungstabelle liefert der gemeinsame Lobby-Kern (anvil re/lobby_server.h), das
// Protokoll NFLB steckt in engine/net/. Der Server leitet nie Spielverkehr weiter.
//
// Einstellungen als Umgebungsvariablen NFSU_LOBBY_* oder Kommandozeile (-help zeigt beide), -health prüft den Server.
#include "net/lobby.h"
#include "net/lobby_protocol.h"
#include "re/lobby_server.h"

int main(int argc, char** argv) {
    static const re::lobby::ServerSpec spec{
        "nfsu-lobby", "Lobby-Server für re-nfsu (zeigt, wer hostet, und vermittelt; kein Spielverkehr)",
        "NFSU_LOBBY", nfsu::net::kDefaultLobbyPort,
        300,          "nflb-1",
        "nfsu"};
    return re::lobby::serve<nfsu::net::LobbyProtocol>(spec, argc, argv);
}
