# Architecture

re-nfsu is an unofficial fan-made engine: a static library (`engine/`) with a few small programs on top of it. Everything is C++17, built for Windows XP (`v141_xp`, Win32), Direct3D 9 on Windows and OpenGL elsewhere, no third-party libraries on Windows.

## Programs

| Target | Folder | Purpose |
|---|---|---|
| `nfsu.exe` | `app/` | The game: main loop, one class per mode |
| `nfsu_test.exe` | `tests/` | All tests (`NFSU_TEST`, `NFSU_TEST_DATA`; runner from anvil); cases that need game data are marked and skipped without it |
| `nfsu_validate.exe` | `validate/` | Loads every data file and renders every car and track offscreen |
| `nfsu-lobby` | `lobby_server/` | Lobby server for network play: lists who is hosting and introduces players (no game traffic). Runs as a small Docker container on Linux; built from `engine/net` only |

## Layers

A module only includes modules from the layers below it, or the ones named in its row.

| Layer | Module | Content | Includes |
|---|---|---|---|
| Shared | anvil | Code shared with the sister projects, namespace `re`: log, background mode, scaling, memory limit, leak check, test runner | nothing |
| Base | `engine/core` | Byte readers, files, maths; log and background mode forward to anvil | anvil |
| Base | `engine/platform` | Window, keyboard, joystick (DirectInput 8), UDP socket | core, net (`transport.h`, packet size) |
| Data | `engine/assets` | Chunk files, JDLZ, textures, solids, scenery, track data, collision data | core |
| Data | `engine/media` | Movie demuxer, MAD decoder, playback clock | audio (EA XA), core |
| Data | `engine/net` | Lobby protocol and the adapter to the shared lobby core in anvil; sessions between games (host, player, LAN search). No system headers and no sockets, so tests run without a network | anvil |
| Data | `engine/audio` | DirectSound device, mixer, EA XA and stream banks, which sound plays when (race and menu sounds, music playlist, MP3s of the player) | core |
| Simulation | `engine/physics` | Vehicle dynamics, car data, collision queries | assets, core |
| Simulation | `engine/game` | Race rules, routes, AI, scoring, career. No graphics | physics, assets, platform, config (bindings), core |
| Simulation | `engine/netrace` | A race between games: messages, common clock, places by the host; drives a `RaceSimulation` ([module-net.md](module-net.md#the-race)). `engine/game` knows nothing of the network | game, physics, net, core |
| Renderer | `engine/render` | the interface to the graphics card and its backends, Direct3D 9 and OpenGL ([render-backends.md](render-backends.md)) | core, platform |
| Drawing | `engine/gfx` | shaders, textures, car materials, sprites, UI rectangle | render, assets, core, anvil (scaling) |
| Drawing | `engine/fx` | Particles, flares, speed blur | gfx, physics, assets, core |
| Drawing | `engine/scene` | City streaming, car models, cameras | gfx, fx, physics, platform, assets, core |
| Interface | `engine/frontend` | The original menu packages (FEng), fonts, language, menu flow, options screens, pause menu, result pages | gfx, game, platform, assets, config, core |
| Interface | `engine/hud` | In-race HUD and track map | frontend, gfx, assets, config (options), core |
| Test player | `engine/autopilot` | The autopilot: reads menus, race and career (const only) and produces menu keys, typed characters and a gamepad state; no state is ever set | frontend, game, physics, assets, config, core |
| Settings | `engine/config` | `nfsu.ini`: one reader and writer for the game, tests and launcher; options and the control bindings as plain data (`bindings.h`, `game_options.h` include no other module) | gfx/viewport (window modes) |
| Tools | `engine/validation` | Checks and reports used by `nfsu_validate` | assets, core |

Two rules follow from the table:

- `engine/game` and `engine/physics` never include drawing code. A whole race runs headless in the tests (`game/race_simulation.h`), and the career can be played through without a window.
- Programs hold only glue: reading options, creating the window and device, wiring input to the simulation and the simulation to the renderers. Logic that two programs need lives in `engine/`.

[anvil](https://github.com/maluramichael/anvil) is fetched by CMake (`FetchContent`) on a fixed tag; changes go into anvil, then the tag is raised with `tools/anvil_bump.py`. The format step of `tools/check.py` fails if the tag is not `vX.Y.Z`.

## Data flow

```
game installation (Cars/, Tracks/, FrontEnd/, Global/, Sound/, ...)
        |
        v
engine/assets, engine/audio       parse the original formats into plain structs
        |
        +--> engine/physics, engine/game      simulate (fixed inputs, no graphics)
        |            |
        |            v  car poses, race state
        +--> engine/gfx, scene, fx, hud, frontend     draw
```

Nothing from the installation is converted or cached on disk. Files are read when a mode starts.

## Traffic

Traffic crosses four layers. `engine/assets/road_network` reads the road graph of a track (sections, lanes, links, spawn points). `engine/game/traffic` runs it without graphics: placing and recycling cars around the player, driving them along their lane, giving a car vehicle physics once it is hit. Its random numbers come from `RaceSetup::seed`. `engine/game/race_simulation` owns it next to the racers, so race ranking never sees traffic, and hands it to the opponents as `RoadObstacle`s. `engine/scene/traffic_models` draws it from plain poses, since `scene` must not include `game`; `app/race_mode` connects the two. See `docs/module-traffic.md`.

## Tables from the executable

The repository holds no game files. Rules and data are read from the installation wherever it has them. These tables exist only in `Speed.exe` 1.4 and are written into the code. The project owner decided on each of them; any further table needs a new decision:

| Table | Address | Code |
|---|---|---|
| Shift window per performance class and gear | 0x6fff60 | `physics/drag_shift.cpp` |
| Surface grip, slide and rolling resistance | 0x6ef2f0 | `physics/surface_table.cpp` |
| Parts that count for reputation stars | 0x6ee3d8 | `game/car_reputation.cpp` |
| Unique vinyls the shop never offers | 0x4e2680 | `game/livery_shop.cpp` |
| EA Trax titles, artists and albums (26 rows of 3) | 0x6f4d08 | `audio/song_titles.cpp` |
| Menu situation to speech event (NFS-5784) | 0x6f6bc8, 0x6fa5d0, 0x6fa738, 0x6fa7f0 | `audio/speech_data.cpp` |
| Part of the city to ambience (NFS-6433) | 0x6f4f78 to 0x6f6ec8, 0x704e50 | `audio/ambience_data.cpp` |
| Online reputation bonus per track (NFS-6683) | 0x438b60 | `game/online_reputation.cpp` |
| Ids of the menu sounds (30 values) and which screens change them (NFS-7654) | 0x4ccd20 to 0x4cd0d0, 0x505f32, 0x50a2bc, 0x746c04, 0x746c90 | `audio/race_sounds.cpp`, `frontend/screen_sounds.cpp` |
| Tips of the loading page, 15 of 22 rows with 5 values each: picture, two texts, priority, limit (NFS-7670) | 0x6fa290 | `frontend/loading_tips.cpp` |
| Cheat codes: text, kind and value of 33 rows (NFS-7673) | 0x706918 | `game/cheat_codes.cpp` |
| Graphics controls of Customize Display Settings: 13 values | 0x700e74, 0x700e78, 0x700e7c, 0x700e80, 0x700e8c, 0x700e90, 0x700e98, 0x700e9c, 0x700ea0, 0x700ea4, 0x700ea8, 0x700eb0, 0x700eb4 | `config/graphics_options.h`, `app/graphics_wiring.h` |

Each has its address in a comment and a test. Only the columns the engine uses are kept.

## The main loop

`app/main.cpp` reads the command line (`app/options.h`) and `nfsu.ini` (`engine/config/settings.h`, precedence: command line, ini, default), opens window and device (`app/display.h`) and runs one `Mode` at a time (`app/mode.h`):

1. `update(dt)`: input, simulation, menu logic
2. `draw()`: between `begin_frame` and `end_frame`
3. A mode asks for the next one with a `ModeRequest`. The old mode is destroyed first, so two cities are never in memory.

Shared services (window, device, audio, display, career, settings) are passed in a `Context`. The options menu changes `Context::settings`; the menu mode hands volumes to `GameAudio`, window changes to `Display` (applied by the main loop after the device resources are released) and writes `nfsu.ini`. During a race the pause menu (`frontend/pause_menu`) edits the same settings; the race mode applies what changed (`RaceOptionEffects`) to sound, camera, transmission, HUD and input, and writes `nfsu.ini`.

## Time

There is one time source, `core/frame_clock.h`, fed by the main loop with the wall clock or with fixed steps. Logic, picture and sound take their step from it; no scene reads the clock itself. Mode changes and loading go through `FrameClock::jump()`. A movie follows its sound track (`media/movie_clock.h`); in fast forward it stays silent. `tests/test_timeline.cpp` checks that sound and picture stay together after a skip, a load, a scene change, at 50 and 60 Hz and in fast forward.

## Test and capture switches

`-event-id <n>` starts career event n without the menu, applies and saves the result and exits (`app/career_direct.h`).

Unattended runs never take focus, never go fullscreen and make no sound (`core/background.h`, `NFSU_BACKGROUND`). `-shot` saves the back buffer, `-keys` feeds the menu and the pause menu, `-profiles <folder>` turns player profiles on for such a run (they are off with `-career`, with `-keys` alone and in the background), `-autodrive` lets the race AI drive the player car, `-overcar <power>[,<grip>]` makes the player car stronger, `-fixed-dt` makes runs repeatable. `-turbo` runs the fixed step as fast as the CPU allows and draws only the frames needed for `-shot`.

## The autopilot

`-autopilot` plays the game from program start, meant to reach the credits (how far it gets today: `docs/durchspielen.md`): intro movies, profile name entry, menus, every career event over map and briefing, performance parts bought in the shop and visual parts where a tournament asks for reputation stars, the pages after each race, log out and reload of the profile after every event, finale, credits. `engine/autopilot` only reads (`Scene`, all const) and answers with inputs; `app/autopilot_glue` types them into the window and hands the race its gamepad as one more input source. Its drivers look ahead by simulating copies of the car (with a copy of the drag lane choice or of the drift score) on up to twelve threads; nothing in the running race is changed. It drives the cars the career sells, without a help; the over-car (`-overcar`) is an option and counted in the result line. `-showcase` is the same run in a visible window that takes no focus (`-showcase-window`, `-showcase-speed`, `-showcase-sound`); it closes itself ten seconds after the end unless `-showcase-hold` is given. `tools/autopilot.py` runs it hidden with an outer time limit and checks the result; see `docs/durchspielen.md`.

## Checks

`uv run --no-project python -I tools/build.py` is the shipping build (`v141_xp`). `uv run --no-project python -I tools/check.py` checks the own code with the tools of Visual Studio 2022, in separate Ninja and v143 builds under `.local/build-check` (CMake variable `RE_CHECK`, binaries in `.local/bin-asan` and `.local/bin-leak`):

| Step | What it does |
|---|---|
| `format` | clang-format over all own code without changing it (`.clang-format`), the fixed anvil tag, and parameters that `if constexpr` leaves unused (`tools/check_unused_parameters.py`) |
| `tidy` | clang-tidy (`.clang-tidy`: bugs and performance, no style) over the changed `.cpp` files, `-All` for every file |
| `xp` | the release build (`v141_xp`, like `tools/build.py`) in `.local/build-check/xp`. It runs beside the other steps. Without the toolset it only says so |
| `asan` | the tests under AddressSanitizer |
| `leak` | a debug build where every test case runs twice; memory left over by the second run is a failure. Test cases must be repeatable |

Without arguments it runs `format`, `tidy`, `xp`, `asan` and `linux`; `--only <steps>` picks steps. The tests run without game data unless `--full` is given, which also adds `leak` and leaves out `xp`. Each test process is limited to 3 GB (`NFSU_TEST_MEM_MB`). A false positive of the linter gets a `NOLINTNEXTLINE(check): reason` at the place.

CI runs `--full` without game data and then makes the release build itself. A run in which no test case ran fails.

On Windows the hook runs only `format`, `tidy` and `xp`, so warnings that only v141_xp reports (C4307, for example) stop the push. A push from macOS or Linux has no such compiler. Unused parameters (MSVC C4100, an error in the release build) are therefore found by clang-tidy (`clang-diagnostic-unused-parameter`), on the Mac by the build. A parameter that only one branch of `if constexpr` uses is reported by v141_xp alone: v143 and clang accept it, so `tools/check_unused_parameters.py` reads the text on both systems. Other warnings that only v141_xp has show up after a push from there, in the release build of the CI.

A test case that gets no Direct3D 9 device (`D3DERR_NOTAVAILABLE` or `D3DERR_DEVICELOST` from `CreateDevice`, for example while the screen sleeps) is reported as skipped, not as passed: `tests/no_device.h` moves it to `skipped` in `test-results.json`, so `tools/progress.py` does not record the run. `nfsu_validate` ends with exit code 77 in that case. Every other device error stays a failure.

## Where to read more

[`README.md`](README.md) in this folder is the index of all notes. The module notes and the plan are in German. They name the source of every format and rule.
