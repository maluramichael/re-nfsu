# nfsu-lobby als Container, nach der Vorlage games/Dockerfile.vorlage aus re/game-master-server (Playbook Abschnitt 40).
# Baukontext ist die Wurzel des Repos; .dockerignore lässt nur engine/net, common und lobby_server durch.
# Das Base-Image muss vor dem ersten FROM als ARG stehen (Name BASE). Ohne das Image lokal: --build-arg BASE=scratch.
ARG BASE=game-master-base:1

# Bauen: Alpine (musl), vollständig statisch gelinkt und gestrippt.
FROM alpine:3.21 AS build
RUN apk add --no-cache g++ make
WORKDIR /src
COPY engine/net engine/net
COPY common common
COPY lobby_server lobby_server
RUN make -C lobby_server CXXFLAGS="-Os -ffunction-sections -fdata-sections" LDFLAGS="-static -Wl,--gc-sections -s"

# Laufen: Base-Image (leer, Benutzer 65534) plus genau eine Datei.
FROM ${BASE}
COPY --from=build /src/lobby_server/nfsu-lobby /nfsu-lobby
# Ein UDP-Port; Einstellungen nur über Umgebungsvariablen NFSU_LOBBY_* (Werte in der compose.yaml des Servers).
EXPOSE 26191/udp
# Ohne Shell und curl: das Programm prüft sich selbst (-health fragt 127.0.0.1 an, Exit 0 = gesund).
HEALTHCHECK --interval=30s --timeout=5s --start-period=5s --retries=3 CMD ["/nfsu-lobby", "-health"]
ENTRYPOINT ["/nfsu-lobby"]
