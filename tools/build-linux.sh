#!/bin/sh
# Build re-nfsu natively on Linux with clang or gcc and SDL2.
#   tools/build-linux.sh [-t]          builds into .local/build-linux, binary .local/build-linux/app/nfsu; -t runs nfsu_test
# Game data: directory from NFSU_GAME_DIR, else ~/Games/nfsu.
# anvil (shared code) comes from FetchContent at the tag in CMakeLists.txt; ANVIL_DIR=<path> uses a local checkout instead
# (FETCHCONTENT_SOURCE_DIR_ANVIL).
# Requirements: cmake (3.20 or newer), a C++17 compiler, SDL2 and OpenGL development headers (for example
# libsdl2-dev and libgl1-mesa-dev on Debian/Ubuntu).
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-linux"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
# A bare --parallel is an unlimited "make -j" with Makefiles.
cmake --build "$build" --parallel "$(nproc)"
if [ "${1:-}" = "-t" ]; then
  game=${NFSU_GAME_DIR:-$HOME/Games/nfsu}
  # No sound, memory limit for test runs: tests run without a window in the foreground.
  SDL_AUDIODRIVER=dummy NFSU_BACKGROUND=1 NFSU_TEST_MEM_MB=${NFSU_TEST_MEM_MB:-4096} "$build/tests/nfsu_test" "$game"
fi
