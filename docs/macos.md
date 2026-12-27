# macOS-Build (nativ, SDL2 und OpenGL)

Stand 15.12.2026. Die Engine baut auf macOS nativ mit clang (Apple Silicon, arm64), ohne Wine oder eine andere Kompatibilitätsschicht. Der Windows-Pfad (XP, Direct3D 9, DirectSound, Win32) bleibt unverändert; jede Plattform hat genau eine Umsetzung der Plattformteile, CMake wählt sie nach Dateinamen (`_win32`, `_dsound` gegen `_posix`, `_sdl`).

## Bauen und starten

```
brew install cmake sdl2
sh tools/build-mac.sh -t        # baut nach .local/build-mac und lässt nfsu_test laufen
.local/build-mac/app/nfsu -data ~/Games/nfsu
```

Das erste Konfigurieren lädt anvil (gemeinsamer Code, fester Tag in `CMakeLists.txt`) von GitHub und braucht Netz. Gegen einen lokalen Checkout: `ANVIL_DIR=<pfad> sh tools/build-mac.sh`.

Spielordner: Kopie der eigenen Installation (Ordner mit `GameData/`), außerhalb des Repos, zum Beispiel per rsync nach `~/Games/nfsu`. Programm und Spieldaten liegen getrennt; `-data` zeigt auf den Ordner. Zum Doppelklicken gibt es `NFSU.app` (nächster Abschnitt). Eine Kopie von `nfsu` im Spielordner (`cp .local/build-mac/app/nfsu ~/Games/nfsu/`) nimmt ohne `-data` den eigenen Ordner; das SDL2 kommt aus Homebrew. Test ohne Fenster im Vordergrund und ohne Ton: `-background -mute` (Umgebung `NFSU_BACKGROUND=1`, `SDL_AUDIODRIVER=dummy`).

## App bundle

`sh tools/build-mac.sh -a` builds `NFSU.app` and installs it to `/Applications`; `tools/make-app-mac.sh` alone packs an existing build to `.local/NFSU.app`. A double click opens the main menu, like `nfsu` without arguments. All switches work on the command line: `/Applications/NFSU.app/Contents/MacOS/nfsu -track 1001`.

- **Game data stays outside of the app.** It looks for `Global/GLOBALB.BUN` in the folder that contains `NFSU.app`, otherwise it uses `~/Games/nfsu`. `-data <folder>` overrides the data folder.
- **Settings, profiles, saves and the log** go to that same folder, never into the bundle: writing there would break the signature, and an update would delete them. The app and `~/Games/nfsu/nfsu` therefore share profiles. The rule is `program_directory()` in `engine/core/file.h`, test `app_bundle_directories`.
- **SDL** is in `Contents/Frameworks`. SDL2 from Homebrew is sdl2-compat, which loads SDL3 from the folder it is in, so both are copied. The script removes every search path into Homebrew and stops if one is left.
- **Icon:** `app/macos/nfsu.icns`, drawn by `tools/make-icon-mac.sh` from `app/macos/icon.svg`: the motif of the Windows icon, nothing from the game.
- **Signature:** ad hoc, which is enough on the Mac that built it. `CODESIGN_IDENTITY="Developer ID Application: ..."` signs with a certificate (not tried). There is no notarization.
- **Not a download yet:** the Homebrew libraries need the macOS version they were built for, and the script writes that version into `LSMinimumSystemVersion`. An app for other Macs needs its own SDL build with an older target.

## Aufbau der Plattformschicht

| Teil | Windows | macOS |
|---|---|---|
| Fenster, Eingabe | `platform/window_win32.cpp` | `platform/window_sdl.cpp` (SDL2, OpenGL-Kontext) |
| Tastencodes | Virtual-Keys | `os.h` nimmt die Werte aus anvil (`re::sdl::vk_from_key`) |
| Ton | `audio/device_dsound.cpp` | `audio/device_sdl.cpp` (anvil `re::sdl::AudioOutput`) |
| Joystick | `platform/joystick_win32.cpp` | `platform/joystick_sdl.cpp` |
| Dateien, Dateiabbild, Sperre | Win32 | POSIX (`file_posix.cpp`, `mapped_file_posix.cpp`) |
| Fehlerfenster | `platform/error_box_win32.cpp` | `platform/error_box_sdl.cpp` |
| Videoaufnahme | `re::VideoRecorder` aus anvil (CreateProcess) | `re::VideoRecorder` aus anvil (popen, ffmpeg per Pipe) |
| Text of the internal menu and the autopilot display | `platform/text_bitmap_win32.cpp` (GDI) | `platform/text_bitmap_mac.cpp` (Core Text) |
| Grafik | Direct3D 9 | nativer OpenGL-Renderer (`engine/render/`) |

Gemeinsamer Code kennt nur `platform/os.h`, `platform/window.h`, `core/file.h` und die Renderer-Schnittstellen (`engine/render/` bzw. Direct3D 9).

## Graphics: native renderer

The renderer is selected separately from the platform with `NFSU_RENDERER=AUTO|D3D9|OPENGL`. Windows defaults to Direct3D 9 (`D3D9`, XP toolset `v141_xp`); macOS and Linux default to the native OpenGL 4.1 Core renderer (`OPENGL`). `D3D9` is rejected on macOS/Linux, and `OPENGL` is not enabled on Windows yet. Shaders live in `shaders/*.hlsl` for Direct3D 9 and `shaders/gl/*.glsl` for OpenGL.

### Measured frame times

`NFSU_GL_PROFILE=1` writes the times per frame (median and 95 %) for update, drawing and present and their spread to `nfsu.log` at the end of a run, on Windows too; with OpenGL also draw calls and state changes. `NFSU_GL_PROFILE=finish` also waits for the graphics card after every frame (`glFinish`). Use it for hidden runs: they never present, so without it their times are only the work of the processor (median 2.5 ms instead of 6.5 ms in the race below).

```
NFSU_GL_PROFILE=finish NFSU_BACKGROUND=1 SDL_AUDIODRIVER=dummy .local/build-mac/app/nfsu -data ~/Games/nfsu \
  -background -mute -career .local/bench.txt -event-id 0 -autodrive -res 4112x2580 -quit 25
```

Measured on an Apple M5 Max in the first career race (event 0, track 1003) at 4112x2580, hidden window, on 2026-12-27 with other work running on the machine:

| Renderer | Frame time |
|---|---|
| Direct3D 9 subset on OpenGL (`3f78001`) | 61 to 76 ms, mean of 5 s each, first 15 s |
| native OpenGL renderer | median 5.1 ms, 99 % below 11.5 ms, first 165 s |

The second row was taken with `NFSU_GL_PROFILE=finish`, so it includes the work of the graphics card. A visible window with vsync was not measured.

One race per mode, measured the same way on 2026-12-27 (4112x2580, 35 s from the start, three opponents and traffic where the mode has them) while other builds loaded all cores:

| Race | Track | median | 95 % below | 99 % below |
|---|---|---|---|---|
| Circuit | 1003 | 8.5 ms | 20.0 ms | 42.6 ms |
| Sprint | 1102 | 8.0 ms | 21.5 ms | 32.0 ms |
| Lap knockout | 1001 | 7.3 ms | 11.5 ms | 17.9 ms |
| Drag | 1201 | 8.6 ms | 16.4 ms | 32.9 ms |
| Drift | 1301 | 4.9 ms | 15.6 ms | 25.4 ms |

## Eigenheiten

- All sizes are real pixels, in `nfsu.ini` and on the command line too; on Retina the window is half as large in points (`PixelScale` in `window_sdl.cpp`, test `window_sizes_are_real_pixels`).
- Exklusives Vollbild gibt es nicht (`EnumAdapterModes` liefert keine Modi), die Anzeige fällt auf randlos zurück.
- Internal menu and autopilot display draw their text through `TextBitmap` (`engine/platform/text_bitmap.h`), with the fonts that both systems ship (Arial, Tahoma). The Mac places glyphs by the rules of GDI (whole pixels, rounded advances, no kerning), so widths and positions are the ones of Windows; only the anti-aliasing of the strokes differs. Test `text_bitmap`.
- clang läuft mit `-ffp-contract=off`, damit die Gleitkommarechnung nicht durch Fused-Multiply-Add abweicht. Der x87-24-Bit-Modus des Windows-Tests (`Fpu24`) entfällt auf arm64.
- Races run bit for bit as on Windows, because the simulation takes its angle functions from `engine/core/sim_math.h` (`docs/race/same-on-all-platforms.md`).
- `long` ist unter macOS 8 Byte breit; Formate nutzen feste Breiten.

## Tested

2026-12-27, hidden and silent, with game data and a fresh profile:

- `nfsu_test` with the launcher cases, without the cases that need Win32 (`display`, `game_folder`, `mem_limit`, `teleport_keys`, `validate_scenarios`). `tests/test_window_posix.cpp` covers the SDL window: sizes on Retina, change of size, loss of focus, Cmd+Enter.
- One race each of circuit, sprint, lap knockout, drag and drift up to the results, with traffic, pause, options and rear view mirror.
- Main menu, car selection, performance, paint, decals, neon, race map, magazines, statistics, options, credits, movies, all pages of the launcher.
- The autopilot from a new profile: prologue and events 1 to 12 won, each on the first attempt.
- `NFSU.app` with the game data beside it.

## Offen

- Gegenprobe der Änderungen am gemeinsamen Code auf Windows.
- By eye and hand: the visible window (borderless, dragging the frame, moving between two displays), sound by ear, a real gamepad.

## Checks before a push

On macOS `.githooks/pre-push` runs `tools/check.sh` in place of `tools/check.py`: clang-format over all files, `tools/check_unused_parameters.py`, clang-tidy with the rules of `.clang-tidy` over the changed `.cpp`, a build with AddressSanitizer and its tests without game data, then `tools/sauber.py --gate`. Findings in code that Windows never compiles are counted in `.sauber-basis-posix.json` (`uv run --no-project python -I tools/sauber.py --only tidy --update` writes it). The tools come through `uvx` in fixed versions. `sh tools/check.sh --fix` formats, `--all` lints every file. A tree that passed is not checked twice.

Only Windows and the CI check for leaks, 32 bit and the files that only the Windows build compiles. clang-tidy is 19.1.0.1 here and 19.1.5 in the CI, and a few checks that misfire on macOS are off (`TIDY_OFF` in the script), so the CI can still find something.

## Launcher

`re-nfsu-launcher` is built too, its window comes from SDL. It finds the game in its own folder or in `~/Games/nfsu`.
