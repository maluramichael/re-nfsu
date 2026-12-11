# nfsu-lobby als Container, nach der Vorlage games/Dockerfile.vorlage aus re/game-master-server (Playbook Abschnitt 40).
# Baukontext ist die Wurzel des Repos; .dockerignore lässt nur engine/net, lobby_server und CMakeLists.txt
# durch. Der Lobby-Kern kommt aus anvil, auf demselben Tag wie im CMake-Bau.
# Das Base-Image muss vor dem ersten FROM als ARG stehen (Name BASE). Ohne das Image lokal: --build-arg BASE=scratch.
ARG BASE=game-master-base:1

# Bauen: Alpine (musl), vollständig statisch gelinkt und gestrippt.
FROM alpine:3.21 AS build
RUN apk add --no-cache g++ make git
WORKDIR /src
COPY engine/net engine/net
COPY CMakeLists.txt ./
RUN tag=$(sed -n 's/^FetchContent_Declare(anvil .*GIT_TAG \(v[0-9.]*\)).*/\1/p' CMakeLists.txt) && test -n "$tag" \
 && git clone -q --depth 1 --branch "$tag" https://github.com/maluramichael/anvil.git /anvil
COPY lobby_server lobby_server
RUN make -C lobby_server ANVIL=/anvil CXXFLAGS="-Os -ffunction-sections -fdata-sections" LDFLAGS="-static -Wl,--gc-sections -s"

# Laufen: Base-Image (leer, Benutzer 65534) plus genau eine Datei.
FROM ${BASE}
COPY --from=build /src/lobby_server/nfsu-lobby /nfsu-lobby
# Ein UDP-Port; Einstellungen nur über Umgebungsvariablen NFSU_LOBBY_* (Werte in der compose.yaml des Servers).
EXPOSE 26191/udp
# Ohne Shell und curl: das Programm prüft sich selbst (-health fragt 127.0.0.1 an, Exit 0 = gesund).
HEALTHCHECK --interval=30s --timeout=5s --start-period=5s --retries=3 CMD ["/nfsu-lobby", "-health"]
ENTRYPOINT ["/nfsu-lobby"]
