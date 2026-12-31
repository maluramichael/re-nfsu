# Launcher (re-nfsu-launcher.exe)

The launcher core and its window come from [anvil](https://github.com/maluramichael/anvil) (`anvil::launcher`, `anvil::launcher_ui`, `docs/launcher.md` and `docs/launcher-ui.md` there). This repository only adds what belongs to the game: theme, controls, ini formats and the game folder check (`launcher/nfsu_launcher.cpp`). Widgets or launcher logic that are missing are added in anvil, not here.

On macOS and Linux the same launcher is built with SDL2; there it asks for the folder with the dialog of the system (Linux: zenity or kdialog, the path can also be typed). The launcher lies beside `nfsu.exe` (after the setup in `%LOCALAPPDATA%\Programs\re-nfsu`, while developing in `.local/bin`), is built like the engine (v141_xp, static runtime, subsystem 5.01) and speaks English only. The start page shows the title picture next to Play, Save, Exit, the game folder and one button per page. "Play" saves, starts `nfsu.exe` and closes the launcher. "Exit" does not save.

## Theme

| Part | Source |
|---|---|
| Title picture | `launcher/art/title.png`, a portrait view rendered by the engine without the HUD |
| Name of the game | `launcher/art/lettering.png` on the title picture, `launcher/art/spine.png` on the spine of the settings pages; both cut from the game's loading screen |
| Icon | `docs/images/icon.png` (`tools/make_icon.py`), `app/nfsu.ico` as the icon of the exe |
| Colours | `theme()`; the test `launcher_theme_is_readable` checks their contrast |

The pictures and the icon are built into the exe. The Archivo fonts of anvil are too; `NOTICE` carries their license.

## Where values are kept

| File | Content |
|---|---|
| `nfsu.ini` beside `nfsu.exe` | everything the engine has a key for. Read and written with the engine's own reader (`engine/config/settings.cpp`): invalid values count as the default, unknown keys and comments stay |
| `launcher.ini` beside it | the game folder (only if it differs from the default), the workshop switches except the one-time ones, "Pass display and intro too" |
| `launcher.log` beside it | what was started |

Only changed values are written. The files are the same as with the launcher of release 0.4.0 and before, so a player's settings stay.

One-time switches count for the next start only, are never written to `launcher.ini` and are not read from an older one: `-background`, `-shot`, `-shot-at`, `-quit`, `-turbo`, `-autopilot`, `-autopilot-from`, `-autopilot-to` and all `-showcase*` (`one_time_switches()`). Otherwise the next "Play" would start invisibly, end by itself or run the autopilot instead of the game. The test `launcher_forgets_one_time_switches` holds the list.

The game writes window mode and size back to `nfsu.ini` when it ends.

The launcher's own window opens in the size it was closed with, also maximized. anvil keeps it in `launcher-window.ini` in the user folder (`%APPDATA%\re-nfsu` on Windows); runs with `-background` or `-size` leave it alone.

## Game folder

The order of the default (`engine/config/game_folder.cpp`, also used by the setup): `-data`, `launcher.ini`, the setup's entry under Apps (value `GameDir`), EA's entry (`HKLM\SOFTWARE\EA GAMES\Need For Speed Underground`, value `Install Dir`, for a 32-bit program under `WOW6432Node`), the folder of the exe. The first candidate with all required files wins (`docs/installer.md` lists them). If one is missing, the start page names it and "Play" stays off.

## Controls

Every setting and every switch of `nfsu.exe` has a control. The test `launcher_covers_every_switch_and_ini_key` reads `app/options.cpp` and the keys of `format_settings`, so a new switch or key fails the test until the launcher knows it.

| Page | Control | Switch or key |
|---|---|---|
| (box) | Game folder | `-data` |
| Game | Skip intro movies | `skip_intro` (`-skipintro`, `-intro`) |
| Online | Lobby server | `lobby` = `<host>[:port]` or `none` ([module-net.md](module-net.md#the-menu)) |
| Match report | Send an anonymous match report, with an example and the public page | `match_report` = `0` or `1` (`-match-report`, [module-net.md](module-net.md#match-report)) |
| Game | Traffic as in the original | `traffic` = `original` or `off` |
| Game | Street props | `street_props` = `original`, `return` or `off` (`-street-props`, [module-street-props.md](module-street-props.md)) |
| Game | Start scene | `start_scene` = `0` or `1` (`-start-scene`, [module-crowd.md](module-crowd.md#camera-and-cars)) |
| Game | Quick race with several tracks | `multi_track` = `0` or `1` ([frontend/quick-race.md](frontend/quick-race.md)) |
| Game | Transmission, Stability control, Shift assist, Speedometer units, Drive camera, Jump camera, Drag cameras, Track line (drag), Damage (drag), Broken lamps go dark (drag) | `transmission`, `stability_control`, `shift_assist`, `speed_units`, `drive_camera`, `jump_camera`, `drag_cameras`, `drag_track_line`, `drag_damage`, `drag_dark_lamps` |
| Game | Track map, HUD gauges, HUD position, HUD leader board, HUD lap info, HUD score, HUD split time | `track_map`, `hud_gauges`, `hud_position`, `hud_leader_board`, `hud_lap_info`, `hud_score`, `hud_split_time` |
| Picture | Window mode, Alt+Enter switches to, Window size | `window` (`-window`), `fullscreen`, `width` and `height` (`-res`) |
| Picture | Whole-number scaling, Borders around menu, VSync | `integer` (`-integer`), `borders` (`-borders`), `vsync` |
| Picture | Renderer*: only the renderers built into the game (Direct3D 9, OpenGL); greyed out with its value if only one is built | `renderer` (`-renderer`), see [render-backends.md](render-backends.md) |
| Picture | Look: As in the original, Enhanced | `look` (`-look`), see [enhanced-look.md](enhanced-look.md) |
| Picture | Reflections in water and mirror: Grow with the screen, Original size | `reflections` (`-reflections`), see [enhanced-look.md](enhanced-look.md#size-of-the-reflections) |
| Picture | Gamma: Original, Console | `gamma` (`-gamma`), see [console-gamma.md](console-gamma.md) |
| Picture | Performance display: Off, Small, Detailed, and its corner | `performance_display`, `performance_corner`, see [module-menu.md](module-menu.md#performance-display) |
| Details | Car reflection update rate and detail, Car shadow, Car headlight, Car geometry detail, Crowds, World detail, Road reflection detail, Light trails, Light glow, Animated texture, Particle system, Motion blur: the rows of "Customize Display Settings" in the game | `gfx_car_reflection`, `gfx_world_env_map`, `gfx_car_shadow`, `gfx_headlights`, `gfx_car_geometry`, `gfx_crowds`, `gfx_world_detail`, `gfx_road_reflection`, `gfx_light_trails`, `gfx_light_glow`, `gfx_texture_animation`, `gfx_particles`, `gfx_motion_blur` |
| Sound | six volumes, 0 to 10; own MP3s instead of the songs of the game ([module-audio.md](module-audio/music.md#music-folder)); EA Trax play mode and songs (easier in the game) | `volume_master`, `volume_speech`, `volume_music`, `volume_sfx`, `volume_car`, `volume_tire`, `music_folder` (`-music-folder`), `own_songs`, `trax_play`, `trax_songs` |
| Controls | per action two keys and one input of a wheel or gamepad | `bind_*` |
| Player 2 | the same for player 2 in [split screen](race/split-screen.md#controls); a key may also be bound by player 1 | `bind2_*` |
| Workshop | Mode, Track, Car, Event, Laps, Opponents | `-mode`, `-track`, `-car`, `-event`, `-laps`, `-opponents` |
| Workshop | Difficulty, Tuning, Traffic, Reverse, Paint, Rims, Career event | `-difficulty`, `-tune`, `-traffic`, `-reverse`, `-paint`, `-rim`, `-event-id` |
| Workshop | AI drives, Over-car, Mute, Debug, Show collision walls | `-autodrive`, `-overcar`, `-mute`, `-debug`, `-walls` |
| Workshop | Host for players, Join host, Port, Player name, Bad line | `-net-host`, `-net-join`, `-net-port`, `-net-name`, `-net-line` |
| Workshop | Time scale, Camera, Menu keys, Movie, Save file, Profiles | `-speed`, `-cam`, `-keys`, `-movie`, `-career`, `-profiles` |
| Workshop | Background mode, Screenshot to, at second, Quit after, Fixed time step, Turbo | `-background`, `-shot`, `-shot-at`, `-quit`, `-fixed-dt`, `-turbo` |
| Workshop | Autopilot, from event, to event | `-autopilot`, `-autopilot-from`, `-autopilot-to` |
| Workshop | Showcase, video, window, speed, sound, hold, without music | `-showcase`, `-showcase-record`, `-showcase-window`, `-showcase-speed`, `-showcase-sound`, `-showcase-hold`, `-showcase-nomusic` |

Notes:

- "Skip intro movies" covers the movies before the main menu only, the story movies of the career always play (`docs/module-movies.md`).
- The lists for track and car are filled from the game folder, typing a value works too. "(Default)" and empty fields add no switch.
- Workshop switches that "Play" would add are named on the start page, so a remembered switch does not run unnoticed. The workshop page shows the whole command line.
- With `-background`, `-shot`, `-quit` or `-turbo` the engine does not read `nfsu.ini`. "Pass display and intro too" then passes `-window`, `-res`, `-integer`, `-borders` and `-skipintro` or `-intro`, and `-traffic 0` if traffic is off; `vsync` stays in `nfsu.ini`.
- Keys are captured as Windows key codes and written with the engine's names, so a German layout keeps its keys. Escape ends the capture; the page's reset button brings the defaults back, Escape included.

There are no mods and no online page, the engine has no mod interface and games are chosen in the menu of the game.

## Switches for runs without a mouse

`re-nfsu-launcher.exe [-data <folder>] [-config <folder>] [-set <id>=<value>] [-tab <page>] [-save] [-play] [-background] [-shot <png>] [-quit] [-size WxH] [-scale N]`

- `-background`, `-shot` and `-quit` turn the background mode on: the window takes no focus, no message box opens, `launcher.ini` is read and not written. The started engine inherits `NFSU_BACKGROUND`.
- In background mode the launcher saves only with `-config <folder>`, which then holds `nfsu.ini`, `launcher.ini` and `launcher.log`. A test run never overwrites a player's settings.
- `-set` takes a control's id (`transmission=manual`, `-mode=race`). `-tab` takes `game`, `picture`, `sound`, `controls` or `workshop`.
- `-play` waits for the game in background mode (5 minutes at most) and returns its exit code. Exit codes: 0 ok, 1 failed, 2 bad arguments, 3 no usable game data.

## Files

| File | Job |
|---|---|
| `launcher/nfsu_launcher.*` | theme, controls, ini formats, game folder check. No window of its own, tested |
| `launcher/main.cpp` | log and `ui::run` |
| `tests/test_launcher.cpp` | switches and keys covered, command line read back by the engine, ini round trip |
| `engine/config/` | `nfsu.ini` and game folder, shared by game, setup and test |

## Checked (2026-12-23, development PC, Windows 11)

- `nfsu_test`, the `launcher_*` cases: 0 failures.
- Every page taken with `-background -shot`, also at 640x480, with a missing game folder and with an invalid value.
- `-play` with `-config`: the engine started in the background with the chosen race and saved its picture.
- Not checked: use by hand (mouse, keyboard, gamepad, folder dialog), Windows XP.
