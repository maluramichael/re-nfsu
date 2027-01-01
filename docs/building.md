# Building

How to build re-nfsu, an unofficial fan-made engine for Need for Speed Underground, from source.

## Windows

Building is done on Windows 10 or 11, it does not work on Windows XP itself. You need:

- Visual Studio 2022 with the "MSVC v141" toolset and "C++ Windows XP Support for VS 2017 (v141)"
- CMake and git
- [uv](https://docs.astral.sh/uv/) for the Python tools
- A Windows 10/11 SDK (for `fxc`, which compiles the shaders to vs/ps_2_0)

```
uv run --no-project python -I tools/build.py     # configures Win32 / v141_xp, builds, runs the tests against .local/game
```

The exes land in `.local/bin`: `nfsu.exe`, the launcher, the setup and `nfsu_test.exe`. Copy the contents of your installation (without the executables) to `.local/game/`. The test program checks the readers and modules against these files; `nfsu_test.exe .local/game <name>` runs one case, `tools/test.py` runs all of them in parallel ([Tests](#tests)). `uv run --no-project python -I tools/validate.py` loads every data file, renders every car and track offscreen and writes a report to `.local/validate/`.

**Version:** launcher, setup and network games show the version from git, the tag without `v` or `dev-<commit>`, with a `+` for uncommitted changes of the code (`cmake/Version.cmake`); `--version` sets another one. Games of different versions do not play together ([module-net.md](module-net.md)). The build scripts take it anew on every run, a plain `cmake --build` keeps the last one.

A tag `v*` builds the Windows setup and the Linux archive on GitHub and publishes a release with both.

## macOS

The engine builds natively on Apple Silicon (clang, SDL2, OpenGL 3.3 minimum, no Wine or other compatibility layer). There is no download yet, you build it yourself:

```
brew install cmake sdl2
sh tools/build-mac.sh -a       # builds NFSU.app with SDL inside and installs it to /Applications
```

Copy your installation to `~/Games/nfsu`, or put `NFSU.app` into the game folder, then double-click the app. Details: [macos.md](macos.md).

## Linux

The engine builds natively on Linux (gcc or clang, SDL2, OpenGL). Build it yourself with `sh tools/build-linux.sh`. `uv run --no-project python -I tools/linux_package.py build` makes the archive for players, engine and launcher, in a Docker container. Details: [linux.md](linux.md).

## Checks

`uv run --no-project python -I tools/check.py` checks format, lint and the tests under AddressSanitizer, with `--full` also for leaks; on macOS and Linux `sh tools/check.sh`. `uv run --no-project python -I tools/check_files.py` refuses game files and decompiled code.

## Tests

```
uv run --no-project python -I tools/test.py              # all cases, half the cores
uv run --no-project python -I tools/test.py -j 4 race_   # only the cases with race_ in their name, 4 processes
uv run --no-project python -I tools/test.py =race_same_everywhere
```

`tools/test.py` starts every case as a process of its own, hidden and silent. All cases with game data (more than 800) take about two minutes with 9 processes on a Mac with 18 cores, and about two and a half minutes with 16 processes on a Windows PC with 32 threads, longer when it is busy (18 minutes in one process there). `tools/build.py` and the `-t` of the build scripts for macOS and Linux use it too.

- Every worker has a copy of the test program in `.local/shard-<n>/`, because the program puts its temp folder beside itself. So start only one run per work tree.
- Network cases run beside the others. Most of them use no real socket. A new one that does takes port 0, and one that starts a hidden game as host passes `-net-port` with `free_port()` (`tests/free_port.h`), never a fixed number.
- Direct3D 9 refuses frames for a moment when another program takes the screen. A case that draws and counts begins its frames with `begin_frame_when_ready` (`tests/wait_for_frame.h`), it waits like the game does and fails with a clear text when the device stays away.
- A quarter of the workers takes the cases under 2 s first, shortest first, so a broken quick case shows after seconds. All other cases go longest first. `.local/test-times.json` remembers how long each took.
- `NFSU_TEST_MEM_MB` (default 4096) and `NFSU_TEST_TIMEOUT_S` (default 1800) hold for each process.
- A failed case shows its output, and the run ends with exit code 1. A case without a verdict (crash, time limit) counts as failed.
- A run without a filter writes `.local/bin/test-results.json`, on every system, for `tools/progress.py --record`.

## Layout

| Folder | What is in it |
|---|---|
| `engine/core`, `engine/assets` | bytes, files, maths; chunk files, JDLZ, textures, models, track data |
| `engine/render`, `shaders/` | Renderer interface with a Direct3D 9 backend (Windows) and an OpenGL 3.3 backend (macOS and Linux): [render-backends.md](render-backends.md) |
| `engine/gfx` | shaders, materials, car lighting, sprites |
| `engine/scene`, `engine/fx`, `engine/hud` | city, cars, cameras; blur, particles, flares; race HUD |
| `engine/physics`, `engine/game` | vehicle dynamics; race rules, AI, career |
| `engine/frontend`, `engine/audio`, `engine/media`, `engine/net` | menus; sound; movies; lobby protocol |
| `engine/config`, `engine/platform` | settings and game folder; window and input |
| `app/`, `launcher/`, `setup/`, `winui/` | the game, the launcher, the installer, window code shared by the last two |
| `tests/`, `validate/`, `lobby_server/` | tests, data validation tool, lobby server |

More in [architecture.md](architecture.md).

## Tools

| Tool | For |
|---|---|
| `tools/try.py` | starts a freshly built feature straight at the spot it concerns, without menus (`uv run --no-project python -I tools/try.py sprung`, a list without a name, one line per spot in `tools/try.txt`); with `--shot` it runs invisibly and saves a screenshot to `.local/shots`. Test and background runs keep their window off screen and never take the focus; clicking its taskbar button moves it to the main screen, closing it sends it away again and the run goes on |
| `tools/autopilot.py` | plays the whole game, see the [manual](manual.md#autopilot) |
| `tools/shots.py` | takes the gallery of the README again, list in `docs/images/shots.txt`; `uv run --no-project --with pillow python -I tools/shots.py`. The save games and profiles it needs are written by `tools/gallery_saves.py`; a scene that names another file which is not there stops the run before the first picture |
| `tools/compare_renderers.py` | takes the same scenes with Direct3D 9 (Windows) and OpenGL (WSL) and compares the pictures, `--before <folder>` against an earlier run, `--times` for the frame times; scenes and limits in `tools/compare_renderers.txt`. The limits were measured on one machine: when the first run elsewhere fails, look at the pictures, then `--accept` |
| `tools/progress.py` | progress chart, [progress.md](progress.md) and the status block of the README. `--record` takes a full test run whose cases match those in `tests/` (not one from before a rebase); cases that only another system has keep their last result, so runs on Windows and macOS add up |
| `tools/check_unused_parameters.py` | finds parameters that a branch of `if constexpr` leaves unused, only the release build rejects them (C4100) |
| `tools/xp_check.py` | finds imports Windows XP does not have |
| `tools/make_icon.py` | draws the icon of `nfsu.exe` with its red "re" badge, so it is not mistaken for the original game. It uses nothing from the game |

![re-nfsu icon](images/icon.png)
