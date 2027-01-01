# Help us test

re-nfsu is an unofficial fan-made engine for Need for Speed Underground, and it gets better with every fan who tries it. You need your own copy of the game and an evening. No code, no tools. The best testers are people who remember how Need for Speed Underground felt.

The automated tests know that a career can be finished. They do not know whether a car feels right. That is what we ask you for.

## How it works

1. Install the [latest release](https://github.com/maluramichael/re-nfsu/releases/latest) and point it to your game ([manual](manual.md)).
2. Pick a line from the table. To start there without the menus, open the launcher, go to Workshop, set "Mode" to Race and pick the event and the track under "Direct start".
3. Drive it next to the original: the real game if you can run it, otherwise the video.
4. [Open an issue](https://github.com/maluramichael/re-nfsu/issues/new/choose) and tell us what differs. "Everything felt right" is a useful report too.

One race looked at closely helps more than a quick run through all of them.

## Jump straight to a race or event

1. In the launcher, open the Game page, switch on "Teleporter for testers" and press Play.
2. Press F10, anywhere in the menus or in a race.
3. Press Page Up once: that is the Teleporter tab.
4. Choose a career event or a track with the left and right arrow keys, move to "Start the event" or "Start on the track" and press Enter.

"After the jump" decides what car you get: yours, the one of a new game, or yours with every performance part. Your save game is not touched.

## What can be played

The video is a [playthrough of the PC original](https://www.youtube.com/watch?v=F9jB3mtl6hc) (its menus are in Polish), the links jump to the first time each thing shows up.

| What | Direct start | In the original |
|---|---|---|
| Prologue, the first race | GO UNDERGROUND on a new profile | [3:00](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=180s) |
| Story movies | career | [5:00](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=300s) |
| Circuit | Circuit, track 1001 | [7:00](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=420s) |
| Sprint | Sprint, track 1102 | [10:20](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=620s) |
| Lap knockout | Knockout, track 1001 | [12:20](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=740s) |
| Visual upgrades | GO UNDERGROUND or QUICK RACE, car selection | [16:10](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=970s) |
| Drift | Drift, track 1301 | [16:20](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=980s) |
| Drag | Drag, track 1201 | [18:20](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=1100s) |
| Tournament | career | [20:00](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=1200s) |
| Performance upgrades | QUICK RACE, car selection | [28:30](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=1710s) |
| Time trial | career | [29:00](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=1740s) |
| The finale | end of the career | [6:58:40](https://www.youtube.com/watch?v=F9jB3mtl6hc&t=25120s) |

The [latest release](https://github.com/maluramichael/re-nfsu/releases/latest) is brand new and barely tested. You can probably play the whole career, from the prologue to the finale: we have driven some of it by hand, but nowhere near all of it. It also has quick races in all these modes, split screen and online play. Smaller details are still missing, such as the loading screen with tips. The full list: [progress.md](progress.md).

## What to look at

**Feel.** Does the car steer, brake and slide the way you remember? Does it turn in too fast or too late? Does the camera follow as it did? Does a jump land right?

**Speed.** How fast is the same car on the same stretch? How long does a lap take? How does nitrous pull? Times and the speedometer beat impressions.

**Collisions and damage.** What happens at a wall, at another car, in traffic? When does the engine blow in a drag race, and how much does a crash cost?

**Mechanics.** Gear changes and the shift light, drift points and multiplier, style points, lap knockout, rewards, money and unlocks. Does anything count that should not, or the other way round?

**Opponents and traffic.** Do the opponents drive the way they did? Do they catch up too much or too little? Is there as much traffic?

**Career.** Race map, briefings, tournaments, movies, magazines: at the right moment and in the right order? Do winning and losing work?

**Languages.** The engine plays in the language of your copy, and the launcher lets you choose another ([manual.md](manual.md#language)). Tell us which copy you have and whether the right language comes up by itself. Is a text cut off, missing or broken? Do menus, movies or speech differ from what you remember? Korean and Chinese are hardly tried: a Chinese copy not at all.

## What a good report has

- the race or menu, and roughly where you were
- what happens here, and what the original does
- how you know: the real game, a video with the time, or your memory. Memory is fine, just say so
- a screenshot or a short clip if something can be seen
- the version of the engine (bottom left in the launcher), your system and the language of your copy
- the difficulty and whether you used keyboard, wheel or pad

Numbers beat adjectives, but a feeling is a start. "The drift ends too early" is enough for us to go and measure it. If you can measure it yourself: "from the start to the bridge, 14 seconds in the original, 11 here".

Please do not attach files of the game. Screenshots and clips are fine.

Whoever sends a report that helps gets a place with their avatar in the [README](../README.md#contributors), if they like. Just say so in the issue.

## Also wanted

- Does it run on a real Windows XP machine?
- Online play between two computers, split screen with two controllers, force feedback on a real wheel.
- The Linux download on a real desktop or a Steam Deck.
- Does it run with your release of the game (which country, which disc or store)?

## Reports of players

What players report for one of our games counts for all of them. Each kind has a test name, the cases are in [tests/test_reports.cpp](../tests/test_reports.cpp) and run without game data and without a window.

| Name | What it checks |
|---|---|
| `report_portable` | the game starts with `-data <folder>` without the launcher, finds the game when it lies in that folder, and keeps settings, saves and log beside the program |
| `report_other_edition` | a copy without the files that not every edition has starts and the log names them; a needed file that is missing gives one message |
| `report_folder_names` | game, program, settings, registry and launcher in folders with an umlaut, a space and a Cyrillic letter (`report_folder_names_*`, also in the tests of files, game folder and launcher). Program folders without write rights have no case yet, see [tools/family.txt](../tools/family.txt) |
| `report_start_failure_log` | the head of `nfsu.log` has version, system and edition; a line for every step of the start |
| `report_wide_screen` | 3440x1440 and 5120x1440: view, interface and mouse reach every edge |
| `report_long_uptime` | the frame time stays exact after weeks of system uptime |
| `report_movies` | a movie that is missing or cannot be read is skipped |
| `report_no_original_content` | no inline assembly, no new byte table of more than 16 values, every picture outside `docs/images` is in `NOTICE` |
| `report_readme` | `README.md` says which Windows, Linux, macOS and editions work, where the log is and how to report |

What the tests and tools use from the original's side: the installation of whoever runs them (`.local/game`, never checked in) and, in `tests/data/`, checksums of movie frames and sound decoded by ffmpeg. No file, picture or code of the game is part of the repository.
