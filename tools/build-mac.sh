#!/bin/sh
# Baut re-nfsu nativ auf macOS (Apple Silicon) mit clang und SDL2 (docs/macos.md).
#   tools/build-mac.sh [-t] [-a]     builds to .local/build-mac, result .local/build-mac/app/nfsu; -t runs nfsu_test
#                                    afterwards, -a packs NFSU.app and installs it to /Applications (make-app-mac.sh)
# Spieldaten: Ordner aus der Umgebungsvariable NFSU_GAME_DIR, sonst ~/Games/nfsu.
# anvil (gemeinsamer Code) kommt per FetchContent auf dem Tag aus CMakeLists.txt; ANVIL_DIR=<pfad> nimmt stattdessen einen
# lokalen Checkout (FETCHCONTENT_SOURCE_DIR_ANVIL).
# Voraussetzung: brew install cmake sdl2 (cmake 3.20 oder neuer).
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-mac"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "$(sysctl -n hw.ncpu)"
for opt in "$@"; do
  case "$opt" in -t | -a) ;; *) echo "unknown option $opt" >&2; exit 2 ;; esac
  if [ "$opt" = "-a" ]; then
    sh "$root/tools/make-app-mac.sh" --install
    continue
  fi
  game=${NFSU_GAME_DIR:-$HOME/Games/nfsu}
  # Kein Ton, Speichergrenze für Testläufe: Tests laufen ohne Fenster im Vordergrund.
  SDL_AUDIODRIVER=dummy NFSU_BACKGROUND=1 NFSU_TEST_MEM_MB=${NFSU_TEST_MEM_MB:-4096} "$build/tests/nfsu_test" "$game"
done
