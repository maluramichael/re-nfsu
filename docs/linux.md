# Linux build (native, SDL2 and OpenGL)

The engine builds natively on Linux with gcc or clang, SDL2 and OpenGL. Linux uses the same POSIX and SDL2 platform parts as macOS ([macos.md](macos.md)) and draws with the OpenGL backend ([render-backends.md](render-backends.md)).

## Build and run

```
sh tools/build-linux.sh -t        # builds into .local/build-linux and runs tools/test.py
.local/build-linux/app/nfsu -data ~/Games/nfsu
```

Requirements: cmake, a C++17 compiler, uv for `-t`, SDL2 and OpenGL 3.3 or newer with development headers (for example `libsdl2-dev` and `libgl1-mesa-dev` on Debian/Ubuntu). The first configure fetches anvil (shared code, fixed tag in `CMakeLists.txt`) from GitHub and needs network. Against a local checkout: `ANVIL_DIR=<path> sh tools/build-linux.sh`.

Game folder: a copy of your own installation (folder with `Global/`, `Cars/`, `Tracks/`), outside the repository, for example by rsync to `~/Games/nfsu`. `NFSU_GAME_DIR` sets the game folder for the tests (default `~/Games/nfsu`). Tests run without sound and without a foreground window (`SDL_AUDIODRIVER=dummy`, `NFSU_BACKGROUND=1`), with the memory limit from `NFSU_TEST_MEM_MB`. `nfsu_test` skips the Win32-only tests (`display`, `game_folder`, `mem_limit`, `validate_scenarios`), same as on macOS. The case `teleport_keys_in_the_program` sends X11 key events to the hidden game; it is only built where CMake finds X11 (`libx11-dev`).

Without a display, run the tests under a virtual one: `xvfb-run -a sh tools/build-linux.sh -t`.

The internal menu (F10) and the autopilot display draw their text with the canvas of anvil and its Archivo fonts, which are built into `nfsu` (`engine/platform/text_bitmap_linux.cpp`). The system needs no font. A letter Archivo does not have comes from DejaVu Sans if that is installed.

## The download

A release carries `re-nfsu-linux-x86_64.tar.gz`: one folder with `nfsu`, `re-nfsu-launcher`, a README for players and the licences. An archive and no AppImage, because the engine keeps `nfsu.ini`, save games and logs beside the program, and an AppImage is read-only inside.

```
uv run --no-project python -I tools/linux_package.py build     # needs Docker, output in .local/bin
uv run --no-project python -I tools/linux_package.py try --image fedora:43 --data ~/Games/nfsu
```

- `build` compiles in AlmaLinux 8 (`tools/linux/Dockerfile`), whose glibc 2.28 is the oldest the programs then start on, and runs the tests without game data. A program built on Ubuntu 24.04 would ask for glibc 2.38 or so and not start on Debian 12 or Ubuntu 22.04.
- SDL2 and the C++ library are linked into the programs. The script stops if a program needs either from the system, or a newer glibc.
- `try` unpacks the archive on another distribution, starts launcher and game on a virtual screen and reads the log. With `--data` the game drives a race and leaves a picture in `.local/linux-try`.
- Docker builds for the processor it runs on: on an ARM Mac the archive is called `aarch64` and is good for trying only.
- GitHub does both steps on every push (job `linux` in `.github/workflows/build.yml`, Debian 12) and keeps the archive as an artifact of the run.

## Tested

Ubuntu 24.04 in WSL2: gcc 13 and clang 18 build it, all tests pass with game data (gcc, Mesa llvmpipe under xvfb), also on a case-sensitive copy of the data with lower-cased names. The archive (2026-12-27, containers with Mesa llvmpipe on a virtual screen): launcher and game start on Debian 12, Ubuntu 20.04 and 22.04 and Fedora 43. On Ubuntu 22.04 it drew a race, on Debian 12 the launcher started the game up to the main menu. gcc 13 (Ubuntu 24.04) and gcc 14 (Debian 13), both on arm64, build engine, game, launcher and tests without warnings (2026-12-28).

Not tried: a real desktop with a GPU, a Steam Deck, a real Wayland desktop, sound output, gamepads, the folder dialog of the launcher.

## Wayland

SDL 2 picks X11 (XWayland on a Wayland desktop) by itself, also in WSLg. Only `SDL_VIDEODRIVER=wayland` leads to what follows.

A build against the SDL of Ubuntu 24.04 (2.30.0) with libdecor 0.2.2 and its GTK plugin can end with a segmentation fault when a window closes, seen in WSLg with `nfsu_test ... render_`. It happens only now and then, mostly after GTK has warned `gdk_seat_get_keyboard: assertion 'GDK_IS_SEAT (seat)' failed`. The crash is inside SDL, not in our code:

```
wl_proxy_destroy        libwayland-client (the wl_output was freed before)
Wayland_VideoQuit       SDL 2.30.0
SDL_QuitSubSystem
nfsu::Window::~Window   engine/platform/window_sdl.cpp
```

A program of 30 lines that only opens and closes SDL windows crashes at the same address. What helps:

- `SDL_VIDEO_WAYLAND_ALLOW_LIBDECOR=0`: no crash seen without libdecor. On GNOME the window then has no title bar.
- `SDL_VIDEODRIVER=x11`, the default.
- A newer SDL: no crash seen with 2.32.10, also not with `SDL_DYNAMIC_API=<path to its libSDL2>` on a finished program.

The download is not affected: it has SDL 2.32.10 built in, without libdecor.

## Open

- No setup: the archive is unpacked by hand, no entry in the menu of the desktop.
- Window, input, audio and graphics use the shared POSIX/SDL2 and OpenGL parts; their limits are listed in [macos.md](macos.md).
