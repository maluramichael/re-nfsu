# Architecture

re-nfsu is a static engine library (`engine/`) with a few small programs on top of it. Everything is C++17, built for Windows XP (`v141_xp`, Win32), Direct3D 9, no third-party libraries.

## Programs

| Target | Folder | Purpose |
|---|---|---|
| `nfsu.exe` | `app/` | The game: main loop, one class per mode |
| `nfsu_test.exe` | `tests/` | All tests; cases that need game data are marked and skipped without it |
| `nfsu_validate.exe` | `validate/` | Loads every data file and renders every car and track offscreen |

## Layers

A module only includes modules from the layers below it, or the ones named in its row.

| Layer | Module | Content | Includes |
|---|---|---|---|
| Base | `engine/core` | Byte readers, files, maths, log, background mode | nothing |
| Base | `engine/platform` | Window, keyboard, joystick (DirectInput 8) | core |
| Data | `engine/assets` | Chunk files, JDLZ, textures, solids, scenery, track data, collision data | core |
| Data | `engine/media` | Movie demuxer, MAD decoder, playback clock | audio (EA XA), core |
| Data | `engine/audio` | DirectSound device, mixer, EA XA and stream banks | core |
| Simulation | `engine/physics` | Vehicle dynamics, car data, collision queries | assets, core |
| Simulation | `engine/game` | Race rules, routes, AI, scoring, career. No graphics | physics, assets, platform, core |
| Drawing | `engine/gfx` | Direct3D 9 device, shaders, textures, car materials, UI rectangle | assets, core |
| Drawing | `engine/fx` | Particles, flares, speed blur | gfx, physics, assets, core |
| Drawing | `engine/scene` | City streaming, car models, cameras | gfx, fx, physics, platform, assets, core |
| Interface | `engine/frontend` | The original menu packages (FEng), fonts, language, menu flow | gfx, game, platform, assets, core |
| Interface | `engine/hud` | In-race HUD and track map | frontend, gfx, assets, core |
| Settings | `engine/config` | `nfsu.ini`: one reader and writer for the game, tests and launcher | gfx/viewport (window modes) |
| Tools | `engine/validation` | Checks and reports used by `nfsu_validate` | assets, core |

Two rules follow from the table:

- `engine/game` and `engine/physics` never include drawing code. A whole race runs headless in the tests (`game/race_simulation.h`), and the career can be played through without a window.
- Programs hold only glue: reading options, creating the window and device, wiring input to the simulation and the simulation to the renderers. Logic that two programs need lives in `engine/`.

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

## The main loop

`app/main.cpp` reads the command line (`app/options.h`) and `nfsu.ini` (`engine/config/settings.h`, precedence: command line, ini, default), opens window and device (`app/display.h`) and runs one `Mode` at a time (`app/mode.h`):

1. `update(dt)`: input, simulation, menu logic
2. `draw()`: between `begin_frame` and `end_frame`
3. A mode asks for the next one with a `ModeRequest`. The old mode is destroyed first, so two cities are never in memory.

Shared services (window, device, audio, display, career) are passed in a `Context`.

## Time

There is one time source, `core/frame_clock.h`, fed by the main loop with the wall clock or with fixed steps. Logic, picture and sound take their step from it; no scene reads the clock itself. Mode changes and loading go through `FrameClock::jump()`. A movie follows its sound track (`media/movie_clock.h`); in fast forward it stays silent. `tests/test_timeline.cpp` checks that sound and picture stay together after a skip, a load, a scene change, at 50 and 60 Hz and in fast forward.

## Test and capture switches

`-event-id <n>` starts career event n without the menu, applies and saves the result and exits; `-autocareer <count>` drives the next open events one after another (with `-testpilot -turbo` in seconds per event) and logs a summary (`app/career_direct.h`).

Unattended runs never take focus, never go fullscreen and make no sound (`core/background.h`, `NFSU_BACKGROUND`). `-shot` saves the back buffer, `-keys` feeds the menu, `-autodrive` and `-testpilot` drive the player car, `-fixed-dt` makes runs repeatable. `-turbo` runs the fixed step as fast as the CPU allows and draws only the frames needed for `-shot` (a 100 second race takes about 14 s, about 4 s with `-speed 4`).

## Where to read more

The module notes in `docs/module-*.md` and the plan in `docs/xp-build.md` are in German. They name the source of every format and rule.
