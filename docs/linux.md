# Linux build (native, SDL2 and OpenGL)

The engine builds natively on Linux with gcc or clang, SDL2 and OpenGL. The Windows path (XP, Direct3D 9, DirectSound, Win32) stays unchanged; Linux uses the same POSIX and SDL2 platform parts as macOS ([macos.md](macos.md)).

## Build and run

```
sh tools/build-linux.sh -t        # builds into .local/build-linux and runs nfsu_test
.local/build-linux/app/nfsu -data ~/Games/nfsu
```

Requirements: cmake, a C++17 compiler, SDL2 and OpenGL development headers (for example `libsdl2-dev` and `libgl1-mesa-dev` on Debian/Ubuntu). The first configure fetches anvil (shared code, fixed tag in `CMakeLists.txt`) from GitHub and needs network. Against a local checkout: `ANVIL_DIR=<path> sh tools/build-linux.sh`.

Game folder: a copy of your own installation (folder with `GameData/`), outside the repository, for example by rsync to `~/Games/nfsu`. `NFSU_GAME_DIR` sets the game folder for the tests (default `~/Games/nfsu`). Tests run without sound and without a foreground window (`SDL_AUDIODRIVER=dummy`, `NFSU_BACKGROUND=1`), with the memory limit from `NFSU_TEST_MEM_MB`. `nfsu_test` skips the Win32-only tests (`display`, `game_folder`, `launcher`, `mem_limit`, `validate_scenarios`), same as on macOS.

## Open

- Track 1102 diverges on non-Windows hosts: on Linux x86_64 `style_race_sim` reports 0 clean sections, the same as on macOS arm64 (`race_ai_finish_all_tracks`, `style_race_sim`; see [macos.md](macos.md)). The cause is probably floating point arithmetic, not investigated.
- CI job for Linux.
- Text in the internal menu and the autopilot display is not drawn on Linux yet.
- Window, input, audio and graphics use the shared POSIX/SDL2 and OpenGL parts; their limits are listed in [macos.md](macos.md).
