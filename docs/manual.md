# Manual

re-nfsu is an unofficial fan-made engine for Need for Speed Underground. It brings no game files, you play with your own copy of the game.

## Requirements

- Windows XP SP3 or newer, including 64-bit Windows 10 and 11.
- A Direct3D 9 graphics card with Shader Model 2.0.
- Or Linux: a 64-bit PC with glibc 2.28 or newer (Debian 10, Ubuntu 20.04, SteamOS 3 or later) and OpenGL 3.3 or newer.
- Your own installed copy of Need for Speed Underground.

No compiler is needed. The engine reads the data files of the installation (`Cars`, `Tracks`, `FrontEnd`, `Global`, `Sound`, `fx`, ...) and draws and simulates the game itself. No code from the original executable runs, there are no hooks and no original DLLs.

Every build checks the setup for x86, subsystem and OS version 5.1 and imports that exist on Windows XP SP3 ([tools/xp_check.py](../tools/xp_check.py)). That is a static check, the current build has not been run on XP hardware yet.

## Editions

Known to work: a German PC copy. The engine reads only the data files, so the version of `Speed.exe` does not matter. Every copy carries the texts of all languages; speech and movies it does not have are left out, and `nfsu.log` names them. Other editions are untested.

## Install

1. Download `re-nfsu-setup.exe` from the [latest release](https://github.com/maluramichael/re-nfsu/releases/latest).
2. Run it and pick your Need for Speed Underground folder. The setup installs for the current user, needs no admin rights and only reads the game folder. The exe is not signed, so SmartScreen warns on the first start.
3. Start "re-nfsu" from the start menu.

Details of the setup: [installer.md](installer.md) (German).

### Linux

1. Download `re-nfsu-linux-x86_64.tar.gz` from the [latest release](https://github.com/maluramichael/re-nfsu/releases/latest) and unpack it to a folder you may write to: `tar xzf re-nfsu-linux-x86_64.tar.gz`. Settings, save games and logs are kept there, beside the programs.
2. Copy the folder of your installed game to the computer, or use the one that Wine, Lutris or Proton made. Upper and lower case in the file names do not matter.
3. Start `./re-nfsu-launcher`, choose that folder and press Play. Without the launcher: `./nfsu -data <game folder>`.

For an update unpack the new archive over the old folder. What does not work yet on Linux: [linux.md](linux.md#open).

## Launcher

![The re-nfsu launcher](images/launcher.png)

The launcher has a control for every setting and command line switch: driving and HUD, window mode and scaling, sound, keys and gamepad, and a workshop page with direct starts and fast test runs. It is the shared launcher of [anvil](https://github.com/maluramichael/anvil). Details: [launcher.md](launcher.md).

## Modes

| Mode (`-mode`) | What it does |
|---|---|
| `menu` (default) | Driver profiles with their own settings and eight save games each, then the main menu from the original FrontEnd packages with original art, fonts and language strings. OPTIONS with control remapping (also from the pause menu), CUSTOMIZE RIDE with body kits, rims, tint and neon. QUICK RACE: mode, car with performance tuning, track with map, length, best time and reverse, and race options (laps, catch-up, traffic, opponent skill, kept per profile) lead into a race and back to the menu afterwards. GO UNDERGROUND: the career with race map, briefings, tournaments, prize money, parts and unlocks, magazines with front pages, rankings and statistics, 112 events up to the final |
| `race` | City with sky, wet-road reflections, headlights and lamp flares; cars with the original car shading model; vehicle physics with collisions, nitrous and performance upgrades (`-tune`), chase and crash cameras, motion blur, tyre smoke, the race HUD, traffic, up to three AI opponents with catch-up, countdown, laps, position, wrong-way detection, pause menu with in-race options (sound, camera, transmission, HUD, controls), results screen, engine and music. Free run (`-event freerun`, [module-free-run.md](module-free-run.md)): alone with traffic and without an end. Drift races (`-event drift`) with the drift handling and scoring; drag races (`-event drag`) with lane changes, rated manual shifting, engine heat and damage, AI opponents, drag HUD and shift statistics (shift windows are an approximation) |
| `track` | Free camera through the city of one track, the player car parked at the start. `-walls` shows the collision walls |
| `car` | One car on display with a rotating camera |

The command line, without the launcher:

```
nfsu.exe -data <game folder>                                   # main menu
nfsu.exe -data <game folder> -mode race -track 1001 -car RX7
nfsu.exe -data <game folder> -mode track -walls
nfsu.exe -data <game folder> -mode car -car SKYLINE
```

Or place `nfsu.exe` in the game folder. All options are listed in [xp-build.md](xp-build.md#nfsuexe) (German).

## Window, settings and movies

Alt+Enter switches between a window and fullscreen (borderless, or exclusive with `-window exclusive`). Menus and the HUD keep the original 4:3 layout and are scaled by whole numbers where possible; around the menu the borders show a blurred, darkened copy of the screen (`-borders black` for plain black). The settings are saved in `nfsu.ini` next to the exe. Sound, camera, HUD and controls are kept per driver profile: a new profile starts with the values of `nfsu.ini`, and what you change in the launcher later applies to every profile.

The engine decodes the original `.mad` movies itself. Intro movies are skipped by default (`skip_intro = 1`, `-skipintro`; `-intro` plays them), story movies play before and after career races, and Escape, Enter or a mouse click skips a movie. `-movie <name>` plays a single one. During a race the mouse pointer is kept inside the window and hidden.

## Controls in the menus

Everything in the menus, the pause menu and the pages after a race works with the mouse alone: point to select, left click to confirm, click the arrows to scroll. The bar at the bottom left has BACK, NEXT and QUIT, on some pages one more entry. Sliders move one step per click on minus, plus or the track. Keyboard: arrow keys, Enter for NEXT, Backspace or Escape for BACK, and the letter shown in the bar for the rest. Details: [frontend/mouse.md](frontend/mouse.md).

## Language

The engine plays in the language of your copy. `language = auto` in `nfsu.ini` takes what the original's installer wrote into the registry, without that entry the speech the copy has, without that English. On the Game page of the launcher, or with `-language German`, you choose one of the nine yourself: English, French, German, Italian, Spanish, Dutch, Swedish, Korean, Chinese. Every copy carries the texts of the other languages, but speech and movies only of its own, so those stay in your copy's language where the chosen one has none. A Western copy has only a placeholder for Chinese and then shows English. A few words of the car shop that the game has no text for (LOCKED, OWNED, BOUGHT, NO CASH, CASH, Price, LV) are English in every language.

## Teleporter for testers

Switch on "Teleporter for testers" on the launcher's Game page (`cheats = 1` in `nfsu.ini`). F10, in the menus or in a race, then has a Teleporter tab (Page Up once) that starts every career event and every track. "After the jump" chooses your car: as carried, as in a new game, or with every performance part. Jumps run on a copy of your career, your save game stays as it is. Details: [module-menu.md](module-menu.md#teleporter-for-testers).

## Autopilot

An autopilot (`tools/autopilot.py`, or `-showcase` to watch) plays the game from program start with the same inputs as a player, in the menus and in the races. On December 31, 2026 it won the prologue and all 112 career events from a fresh profile on Medium and reached the finale and credits in 2 hours 21 minutes without the optional over-car (`-overcar 3,2.2`). Its drivers plan by simulating copies of their own car a few seconds ahead, which a human cannot do. It buys performance and visual parts in the shop menus, takes parts off after lost races to meet slower opponents, and no opponent, rule or time limit is changed. Details are in the [playthrough log](durchspielen.md#stand).

## Problems

Bugs, questions, ideas: open an [issue](https://github.com/maluramichael/re-nfsu/issues) or come to the [Discord](https://malura.de/go/discord?ref=re-nfsu).
