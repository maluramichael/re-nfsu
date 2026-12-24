# re-nfsu

[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-nfsu)
[![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-nfsu)
[![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-nfsu)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

A new engine for Need for Speed Underground (PC, 2003), written from scratch in C++17 with Direct3D 9. It runs on Windows XP SP3 or newer, including 64-bit Windows 10 and 11. It reads the data files of an original installation (`Cars`, `Tracks`, `FrontEnd`, `Global`, `Sound`, `fx`, ...) and draws and simulates the game itself. No code from the original executable runs, there are no hooks and no original DLLs.

You need your own copy of the game. The repository holds no game files. A few small tables of numbers and names that the game rules need, and that exist only in the original executable, are written into the code ([which ones](docs/architecture.md#tables-from-the-executable)).

## Install

1. Download `re-nfsu-setup.exe` from the [latest release](https://github.com/maluramichael/re-nfsu/releases/latest).
2. Run it and pick your Need for Speed Underground folder. The setup installs for the current user, needs no admin rights and only reads the game folder. The exe is not signed, so SmartScreen warns on the first start.
3. Start "re-nfsu" from the start menu.

The launcher has a control for every setting and command line switch: driving and HUD, window mode and scaling, sound, keys and gamepad, and a workshop page with direct starts and fast test runs. It is the shared launcher of [anvil](https://github.com/maluramichael/anvil).

<img src="docs/images/launcher.png" width="640" alt="re-nfsu launcher">

Bugs, questions, ideas: come to the [Discord](https://malura.de/go/discord?ref=re-nfsu).

## Requirements to play

- Windows XP SP3 or newer, including 64-bit Windows 10 and 11.
- A Direct3D 9 graphics card with Shader Model 2.0.
- Your own installed copy of Need for Speed Underground.

No compiler is needed: use the setup from the releases page. Every build checks the setup for x86, subsystem and OS version 5.1 and imports that exist on Windows XP SP3 ([tools/xp_check.py](tools/xp_check.py)). That is a static check, the current build has not been run on XP hardware yet.

## Screenshots

Recorded by `tools/shots.ps1` from the current build.

<!-- gallery:start -->
| | |
|---|---|
| ![Main menu from the original FrontEnd packages](docs/images/menu.jpg)<br>Main menu from the original FrontEnd packages | ![Driver profiles with their own save games](docs/images/profile.jpg)<br>Driver profiles with their own save games |
| ![Circuit race on a wet night street, AI driving the player](docs/images/race.jpg)<br>Circuit race on a wet night street, AI driving the player | ![Career race map with the city plan of the chosen event](docs/images/career.jpg)<br>Career race map with the city plan of the chosen event |
| ![Event briefing with three difficulties](docs/images/briefing.jpg)<br>Event briefing with three difficulties | ![Drift race with points, multiplier and leaderboard](docs/images/drift.jpg)<br>Drift race with points, multiplier and leaderboard |
| ![Drag race with manual shifting, shift light and engine heat](docs/images/drag.jpg)<br>Drag race with manual shifting, shift light and engine heat | ![Sprint through downtown with nitrous and reflections](docs/images/sprint.jpg)<br>Sprint through downtown with nitrous and reflections |
| ![Car selection with the car in 3D](docs/images/cars.jpg)<br>Car selection with the car in 3D | ![Performance upgrades per path](docs/images/tuning.jpg)<br>Performance upgrades per path |
| ![Magazine covers earned in career mode](docs/images/magazines.jpg)<br>Magazine covers earned in career mode | ![A magazine front page with the car you drove back then](docs/images/cover.jpg)<br>A magazine front page with the car you drove back then |
<!-- gallery:end -->

## Status

<!-- status:start -->
**Features: 58 of 68 (85 %).** Data 4/4, Graphics 5/5, Display 5/5, Input 2/2, Interface 10/11, Race 10/13, Career 10/13, Customise 6/6, Game 1/1, Audio 4/5, Extras 1/3. As of 2026-12-10 16:12, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

`nfsu.exe` has these modes:

| Mode | What it does |
|---|---|
| `menu` (default) | Driver profiles with their own save games, then the main menu from the original FrontEnd packages with original art, fonts and language strings. OPTIONS with control remapping (also from the pause menu), CUSTOMIZE RIDE with body kits, rims, tint and neon. QUICK RACE: mode, track and car selection with performance tuning lead into a race and back to the menu afterwards. GO UNDERGROUND: the career with race map, briefings, tournaments, prize money, parts and unlocks, magazines with front pages, rankings and statistics, 112 events up to the final |
| `race` | City with sky, wet-road reflections, headlights and lamp flares; cars with the original car shading model; vehicle physics with collisions, nitrous and performance upgrades (`-tune`), chase and crash cameras, motion blur, tyre smoke, the race HUD, traffic, up to three AI opponents with catch-up, countdown, laps, position, wrong-way detection, pause menu with in-race options (sound, camera, transmission, HUD, controls), results screen, engine and music. Drift races (`-event drift`) with the drift handling and scoring; drag races (`-event drag`) with lane changes, rated manual shifting, engine heat and damage, AI opponents, drag HUD and shift statistics (shift windows are an approximation) |
| `track` | Free camera through the city of one track, the player car parked at the start. `-walls` shows the collision walls |
| `car` | One car on display with a rotating camera |

Working and tested on Windows 11. The first milestone also ran on Windows XP SP3 (GeForce 7800); the current state has not been run on XP yet. Missing pieces are listed in [`docs/xp-build.md`](docs/xp-build.md) (in German): the rear view mirror, split screen, online play, speech and more.

How the engine is put together: [`docs/architecture.md`](docs/architecture.md). Plan, sources and findings per module (in German) are listed in the index [`docs/README.md`](docs/README.md). Addresses in comments and docs refer to `Speed.exe` version 1.4 and say where a rule or constant was found.

## Building

Building is done on Windows 10 or 11, it does not work on Windows XP itself. You need:

- Visual Studio 2022 with the "MSVC v141" toolset and "C++ Windows XP Support for VS 2017 (v141)"
- CMake
- A Windows 10/11 SDK (for `fxc`, which compiles the shaders to vs/ps_2_0)

```
pwsh -File tools/build.ps1     # configures Win32 / v141_xp, builds, runs the tests against .local/game
```

Copy the contents of your installation (without the executables) to `.local/game/`. The test program checks the readers and modules against these files. `pwsh -File tools/validate.ps1` loads every data file, renders every car and track offscreen and writes a report to `.local/validate/`.

### macOS

The engine also builds natively on Apple Silicon (clang, SDL2, OpenGL 4.1, no Wine or other compatibility layer). There is no download yet, you build it yourself:

```
brew install cmake sdl2
sh tools/build-mac.sh -a       # builds NFSU.app with SDL inside and installs it to /Applications
```

Copy your installation to `~/Games/nfsu`, or put `NFSU.app` into the game folder, then double-click the app. Details: [`docs/macos.md`](docs/macos.md).

### Linux

The engine also builds natively on Linux (gcc or clang, SDL2, OpenGL). There is no download, you build it yourself with `sh tools/build-linux.sh`. Launcher and setup are not built there. Details: [`docs/linux.md`](docs/linux.md).

## Running

```
.local/bin/nfsu.exe -data <game directory>                       # main menu
.local/bin/nfsu.exe -data <game directory> -mode race -track 1001 -car RX7
.local/bin/nfsu.exe -data <game directory> -mode track -walls
.local/bin/nfsu.exe -data <game directory> -mode car -car SKYLINE
```

Or place `nfsu.exe` in the game directory. All options are listed in [`docs/xp-build.md`](docs/xp-build.md#nfsuexe).

An autopilot (`tools/autopilot.ps1`, or `-showcase` to watch) plays the game from program start with the same inputs as a player, in the menus and in the races. In its last run from a fresh profile (53 minutes) it won the prologue and all 112 career events and reached the finale and the credits. It uses one help: an overpowered player car (engine torque x3, grip x2.2). Its drivers also plan by simulating copies of their own car a few seconds ahead, which a human cannot do. It buys performance and visual parts in the shop menus, and no opponent, rule or time limit is changed. Details (in German): [`docs/durchspielen.md`](docs/durchspielen.md).

`tools/try.ps1` starts a freshly built feature straight at the spot it concerns, without menus (`pwsh -File tools/try.ps1 sprung`, a list without a name, one line per spot in `tools/try.txt`); with `-Shot` it runs invisibly and saves a screenshot to `.local/shots`. Test and background runs keep their window off screen and never take the focus; clicking its taskbar button moves it to the main screen, closing it sends it away again and the run goes on.

Alt+Enter switches between a window and fullscreen (borderless, or exclusive with `-window exclusive`). Menus and the HUD keep the original 4:3 layout and are scaled by whole numbers where possible; around the menu the borders show a blurred, darkened copy of the screen (`-borders black` for plain black). The settings are saved in `nfsu.ini` next to the exe. The engine decodes the original `.mad` movies itself. Intro movies are skipped by default (`skip_intro = 1`, `-skipintro`; `-intro` plays them), story movies play before and after career races, and Escape, Enter or a mouse click skips a movie. `-movie <name>` plays a single one. During a race the mouse pointer is kept inside the window and hidden.

<img src="docs/images/icon.png" width="64" align="left" alt="re-nfsu icon">

`nfsu.exe` has its own icon with a red "re" badge, on the exe, the window and the taskbar, so it is not mistaken for the original game. It is drawn by [tools/make-icon.ps1](tools/make-icon.ps1) and uses nothing from the game.
<br clear="left">

## Launcher and installer

Both are built by `tools/build.ps1`; a tag `v*` builds them on GitHub and publishes a release. Details: [`docs/launcher.md`](docs/launcher.md), [`docs/installer.md`](docs/installer.md) (in German).

## Layout

`engine/core` (bytes, files, maths), `engine/assets` (chunk files, JDLZ, textures, models, track data), `engine/gfx` (Direct3D 9 device, materials, car lighting), `engine/scene` (city, cars, cameras), `engine/physics` (vehicle dynamics), `engine/game` (race rules, AI), `engine/fx` (blur, particles, flares), `engine/hud`, `engine/frontend` (menus), `engine/audio`, `engine/config` (settings file, game folder), `engine/media` (movie demuxer and decoder), `shaders/`, `app/` (the executable), `launcher/`, `setup/`, `winui/` (window code shared by those two), `tests/`, `validate/` (data validation tool).

## Contributing

Pull requests are welcome, see [CONTRIBUTING.md](CONTRIBUTING.md) for what I look for and what I cannot accept.

## Credits

File formats, names and much of the game's behaviour were learned from the documentation and notes in [Caliko06/need-for-speed-underground-browser](https://github.com/Caliko06/need-for-speed-underground-browser), a browser port of the game. The code here is my own; the sources for each format and rule are named in the code comments and in `docs/`.

## Built with re-nfsu

- [NSFU-BH](https://github.com/segaboy/NSFU-BH) by segaboy: an experimental port to the board of the BootHush emulator, adapted from this engine.

Built something with this? Open an issue and I will add it.

## License

Apache License 2.0, see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE). Please credit Michael Malura (malura.de) when you use this code.

This project is not affiliated with or endorsed by Electronic Arts. Need for Speed is a trademark of Electronic Arts Inc.

## More reverse engineering projects

| Project | Game | What it is |
|---|---|---|
| [re-evermore](https://github.com/maluramichael/re-evermore) | Secret of Evermore (SNES, 1995) | A new C++ engine that converts your own ROM once and then runs on its own data. |
| [secret-of-evermore-re](https://github.com/maluramichael/secret-of-evermore-re) | Secret of Evermore (SNES, 1995) | Reverse-engineering notes, labels and ROM extraction tools. |
| [re-sacredgold](https://github.com/maluramichael/re-sacredgold) | Sacred Gold (2004) | A from-scratch C++ engine that reads the original game data. |
| [re-gruntz](https://github.com/maluramichael/re-gruntz) | Gruntz (1999) | A from-scratch C++ engine that reads the original game data. |
| [re-silver](https://github.com/maluramichael/re-silver) | Silver (1999) | A from-scratch C++ engine that reads the original game data. |
| [re-stta](https://github.com/maluramichael/re-stta) | Starship Troopers: Terran Ascendancy (2000) | The game rebuilt function by function into a native executable. |
| [stta-community-patch](https://github.com/maluramichael/stta-community-patch) | Starship Troopers: Terran Ascendancy (2000) | Unofficial patch that restores missing menu texts and fixes the mouse and the startup crash. |
| [azeroth-survivors-re](https://github.com/maluramichael/azeroth-survivors-re) | World of Warcraft 1.12.1 | A survivors roguelite running on a from-scratch WoW 1.12.1 client engine (Rust + Bevy). |
| [dll-proxy-generator](https://github.com/maluramichael/dll-proxy-generator) | Any Windows game | A tool that creates a proxy DLL sitting between a game and the original DLL. |
