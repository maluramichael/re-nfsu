# Split screen

Two players on one screen: player 1 in the upper half, player 2 in the lower one.

The PC original has no split screen. Its main menu never sets the game type 4 (`Speed.exe 1.4`, main menu handler `0x4b3240`, game type at `0x777b3c`); the console versions had it. The PC files still hold its texts, HUD packages and code paths, and this engine builds on them. The order of the screens and the controls of player 2 are our own.

## Start

QUICK RACE, then SPLIT-SCREEN: mode, the car of player 1, the car of player 2, track, race options. Back goes one step back. With "Several Tracks" switched on the mode list has no free button, then Left or Right switches to the split screen page.

Without the menu: `nfsu.exe -mode race -car PEUGOT -car2 SKYLINE` (also in the launcher under "Direct start").

## Controls

| | Player 1 | Player 2, as delivered |
|---|---|---|
| Drive | the bindings from the settings | W, A, S, D |
| Handbrake, nitrous | as bound | G, F |
| Shift up, down | as bound | E, Q |
| Camera, look back, respot | as bound | V, X, T |
| Pause, clutch | as bound | no key |
| Game controller | the first one, if two are connected | the second one, or the only one |

Player 2 has bindings of their own, two keys and one controller input per action. They can be changed in three places:

- in the game under OPTIONS, CONTROLLER, "Player 2 Controller Setup", also in the pause menu. The page is the one of player 1 (`PC_keyboard_config.fng`, `PC_joypad_config.fng`), the row is our own. Its text (`0xdf35aab4`) comes from the game files, where the PC version never shows it.
- in the launcher on the page "Player 2",
- in the [internal menu](../module-menu.md) (F10) on the tab "Player 2", the first key only.

They are saved as `bind2_*` in `nfsu.ini` and in the options of the player profile, in the form of `bind_*` of player 1.

A key never serves both: in split screen a key bound by both players belongs to player 2, and player 1 has it in all other races. With one controller, player 1 drives with the keyboard. The controller of player 2 follows the bindings of player 2, not those of player 1. Escape or the pause key of either player pauses.

## What the original code says

| Rule | Source in `Speed.exe 1.4` |
|---|---|
| No computer opponents | `0x4b4c6b` |
| Circuit, sprint, drag and drift only, no lap knockout, no free run | `0x4b783f`, `0x4b793f` |
| Catch up: the player behind gets more engine power, up to 8 % at 600 m | `0x429b10`, curve at `0x77a468` |
| HUD packages `2PHudTop.fng` and `2PHudBot.fng` | `0x42b370` |
| Only player 1 has the track map, style points show in drift only | `0x42e620` |
| The rev counter is a bar that grows with the revs, not a needle | `0x4a1064` |

Laps, catch up and traffic are set on the race options page, which has no opponent skill for two players (`0x4b84a0`). With `-car2` catch up is on.

## Own rules and limits

- The picture of a half screen keeps the horizontal angle of view and is moved down, so the own car stays in it.
- No rear view mirror, no jump and crash cameras (their slow motion would slow the other player too).
- No speed blur and no light trails. With the [enhanced look](../enhanced-look.md) also no smooth edges and no glow: those need the scene targets, which cover the whole picture.
- No style points, no records and no statistics go into the profile.
- The race ends when both have finished.

## Untested

Two real controllers at once, and a race played by two people. The tests drive the cars from code and by autopilot.

## Tests

`tests/test_split_screen.cpp`: the menu path, a changed key of player 2 after saving and loading, two drivers with catch up, the HUD masks, and the real program drawing both views.
