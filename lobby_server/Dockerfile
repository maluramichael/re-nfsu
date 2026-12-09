# nfsu-lobby als Container. Baukontext ist die Wurzel des Repos (siehe compose.yaml, .dockerignore lässt nur
# engine/net und lobby_server durch). Statisch gelinkt: ins Image kommt nur das Programm.
# Laufzeit-Basis (muss vor dem ersten FROM stehen): das gemeinsame Base-Image der Lobby-Server (re/game-master-server).
# Ohne das Image lokal bauen: --build-arg BASE=scratch.
ARG BASE=game-master-base:1

FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ make && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY engine/net engine/net
COPY lobby_server lobby_server
RUN make -C lobby_server

# Laufzeit: nur das Programm auf dem Base-Image (leer bis auf Benutzer 65534).
FROM ${BASE}
COPY --from=build /src/lobby_server/nfsu-lobby /nfsu-lobby
USER 65534:65534
EXPOSE 26191/udp
HEALTHCHECK --interval=30s --timeout=5s --start-period=5s --retries=3 CMD ["/nfsu-lobby", "-health"]
ENTRYPOINT ["/nfsu-lobby"]
