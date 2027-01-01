# Quick race: track selection and race options

From QUICK RACE to the start of a race. Read in the disassembly of Speed.exe 1.4 (US); addresses of data are those of that file. Nothing here was compared with the running original.

Code: `engine/game/quick_race.*` (choices and their limits), `engine/frontend/quick_race_flow.cpp` (both screens), `apply_quick_race_options` in `engine/game/race_simulation.cpp`.

## Order of the screens

Mode, car (`MU_QuickRaceCarSelect.fng`), track (`MU_QuickRaceTrackSelect.fng`), options (`MU_QuickRaceOptions_PC.fng`), race. Back goes one step back. Accept on any row of the options starts the race.

## Choices of a mode

The profile keeps one block per mode, `0x4ab510` returns it. The save has a line `quickrace mode track reverse laps skill traffic races unlocked catch_up` for every mode that differs from a new profile.

| Mode | Block | Start | Rows of the options (0x4b8e60) |
|---|---|---|---|
| Circuit | 0x758980 | 0x4b49e0 | laps, catch-up, traffic, skill |
| Sprint | 0x7589a0 | 0x4b4c30 | catch-up, traffic, skill |
| Lap knockout | 0x7589c0 | 0x4b4e60 | catch-up, traffic, skill |
| Free run | 0x7589e0 | 0x4b5090 | traffic |
| Drag | 0x758a88 | 0x4b55b0 | traffic, skill |
| Drift | 0x758ab4 | 0x4b59b0 | laps, skill |
| Several tracks | 0x758a04 | 0x4b52a0 | laps, races, catch-up, traffic, skill |

| Field | Offset | Values, new profile |
|---|---|---|
| Track, direction | +0x08, +0x0c | the last open track that was shown |
| Laps | +0x10 | 1 to 10, 2 (knockout always 3, sprint 1) |
| Skill | +0x14 | easy, medium, hard; medium |
| Traffic | +0x18 | none, minimum, medium, heavy; minimum, drift none |
| Unlocked | +0x1e | 1 |
| Catch-up | +0x1f | on for circuit, sprint and knockout |
| Races | +0x20 | 3 to 8, 3 |

The defaults are set at 0x4aa290 to 0x4aa49a and 0x4aa670. Left and right change a value (0x4b8560 laps, 0x4b85c0 races, 0x4b8650 catch-up, 0x4b8690 traffic, 0x4b86f0 skill), the values wrap around.

**Number of opponents.** The original has no choice for it, there are always three. `-opponents` and the launcher still change it here. What the menu offers about the opponents is their skill: each one rolls it (0x4b4590) by the chosen difficulty (0x4b42a1).

**Mode locks.** The list (0x4b70c0) shows a mode only when its unlocked byte is set: 0x75899e circuit, 0x7589be sprint, 0x7589de knockout, 0x7589fe free run, 0x758aa6 drag, 0x758ad2 drift. The engine checks them too. No code was found that clears one, so every mode is open in the original as well.

## Track selection

| Point | Behaviour | Source |
|---|---|---|
| List | Tracks of the mode forward, then the same in reverse, each sorted by region (+0xa0 of the track table). Drift has no reverse | 0x4ba100, 0x4b9fd0 |
| First choice | Track of the profile, else the first open one, else the first | 0x4ba100 |
| Arrows | Stop at both ends | 0x4bafe0 |
| Name | Reverse tracks have a name of their own and the mark R | 0x4ad6d0 |
| Map | Map of the track, the same as on the race map of the career | 0x4bbc90 |
| Icons | Row of icons with the chosen one in the middle | 0x4b9b92 |
| Length | Only on sprint tracks: "Track Length: 6.4 KMs.", kilometres or miles by the setting. Length is +0x78 of the track table in metres, a mile counts 1600 m. Decimal comma except in English and Korean | 0x4ba6d0 to 0x4ba900 |
| Best time | See [records.md](../race/records.md), hidden on a locked track | 0x4bab90 to 0x4bafc8 |
| Locked track | Lock over the icon, cannot be accepted | 0x5a16f0 |

## Several tracks in a row

The original has the code for it, but the list of modes on the PC never offers it: block 0x758a04, adding a track (0x4b9500), taking one away (0x4b9750), the list of the names (0x4b99c0), start (0x4b52a0). Here it is an option, off by default: `multi_track = 1` in `nfsu.ini`, in the launcher "Quick race with several tracks". It is then the seventh mode.

Circuits and sprints can be mixed in any direction. The races score like the stages of a career tournament, the result pages lead to the next race and at the end show the standings. Back in the track selection takes the last track away.

Our own rules, because the original never shows this mode: the options come before the tracks (their number has to be known first), and the catch-up row counts (0x4b52a0 always turns it on).

## Focus on the options screen

A row consists of several objects. The button hands the messages Highlight, Unhighlight, left and right on to its label, value, bar and arrow: that is answer kind 1 in `MsgR` (message `Ru` to object `Rt`). `PackagePlayer::send` follows it.

## Race options directly from the mode list

`MU_QuickRaceModeSelect.fng` shows the prompt "Race Options" (`Customize` object, `JOY_EVENT_FENG_BUTTON1`, key C) beside the modes. Pressing it opens `MU_QuickRaceOptions_PC.fng` directly for the highlighted mode; Accept sends message `0x9089192b` in the original handler 0x4b7a90: it closes the options package and continues to the quick race car selection of that mode instead of starting the race. The changed options stay in the profile. Back returns to the mode list. Test: `quick_race_direct_options`.

## Assumptions and open points

- The pictures of the package were checked against the code and the game data, not against a recording of the original.

Tests: `tests/test_quick_race.cpp` and `free_run_from_menu`.
