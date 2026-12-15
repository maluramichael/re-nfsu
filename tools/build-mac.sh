#!/bin/sh
# Baut re-nfsu nativ auf macOS (Apple Silicon) mit clang und SDL2 (docs/macos.md).
#   tools/build-mac.sh [-t]          baut nach .local/build-mac, Ergebnis .local/build-mac/app/nfsu; -t läuft danach nfsu_test
# Spieldaten: Ordner aus der Umgebungsvariable NFSU_GAME_DIR, sonst ~/Games/nfsu.
# anvil (gemeinsamer Code) kommt per FetchContent auf dem Tag aus CMakeLists.txt; ANVIL_DIR=<pfad> nimmt stattdessen einen
# lokalen Checkout (FETCHCONTENT_SOURCE_DIR_ANVIL).
# Voraussetzung: brew install cmake sdl2 (cmake 3.20 oder neuer).
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-mac"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel
if [ "${1:-}" = "-t" ]; then
  game=${NFSU_GAME_DIR:-$HOME/Games/nfsu}
  # Kein Ton, Speichergrenze für Testläufe: Tests laufen ohne Fenster im Vordergrund.
  SDL_AUDIODRIVER=dummy NFSU_BACKGROUND=1 NFSU_TEST_MEM_MB=${NFSU_TEST_MEM_MB:-4096} "$build/tests/nfsu_test" "$game"
fi
