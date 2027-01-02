<div align="center">

<img src="docs/images/banner.jpg" alt="Need for Speed Underground, unofficial fan-made engine written in C++" width="100%">

# re-nfsu

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-nfsu) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-nfsu) [![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-nfsu) [![Listed on Decomp Buddy](https://decompbuddy.com/badge.svg)](https://decompbuddy.com/games/need-for-speed-underground-re-nfsu-pc-windows)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**An unofficial fan-made engine for Need for Speed Underground (2003), open source and written from scratch in C++.**

Built by fans of the game, with no connection to the original developers or publishers.

Night streets, your own tuned car and a career from the first race to the finale.<br>
Bring your own copy of the game, the engine does the rest.

**[Download](https://github.com/maluramichael/re-nfsu/releases/latest)** · [Manual](docs/manual.md) · [Help test](docs/testing.md) · [Build it](docs/building.md) · [Progress](docs/progress.md) · [Roadmap](https://github.com/maluramichael/re-games) · [All our games](https://games.devnetik.de)

</div>

> [!NOTE]
> **This is an unofficial fan project.** It is not affiliated with or endorsed by the original developers or publishers. All game names and trademarks belong to their owners.
>
> The engine is new C++ code, written from scratch. This repository contains no game files: the engine reads your own copy of the game.

> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably the whole career, from the prologue to the finale. We have driven some of it by hand, but nowhere near all of it.
>
> **Testers and helpers wanted.** Do you remember how Need for Speed Underground felt? Drive a race next to the original and tell us what is off: the steering, the speeds, drift points, the opponents, or anything in your copy that looks or sounds different. You need your copy of the game, no code. [How to help with testing](docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-nfsu).

## What you get

- **The career from the prologue to the finale**, with race map, briefings, tournaments, prize money, unlocks, magazines and movies.
- **Every race mode**: circuit, sprint, lap knockout, drag and drift, with traffic and up to three opponents.
- **Your own music**: a folder with MP3s instead of the songs of the game, with title and artist on the original display ([docs](docs/module-audio/music.md#music-folder)).
- **Play together**: [split screen](docs/race/split-screen.md) for two, races over LAN or internet for up to four.
- **Performance display**: Ctrl+F11 shows frames per second and, in a network race, the latency to each player. Off by default.
- **The original feel**: physics, rules and scoring follow the original and read values from your copy.
- **Make it yours**: body kits, rims, paint, vinyls, window tint, neon and performance upgrades.
- **Modern screens and controls**: any resolution, window or fullscreen, keyboard, wheel or gamepad, every key can be changed.
- **A launcher** with a control for every setting. No admin rights needed.

## Status

<!-- status:start -->
**146 of 150 known features tested.** As of 2 Jan 2027, details in [docs/progress.md](docs/progress.md).

<p align="center">
<picture>
<source media="(prefers-color-scheme: dark)" srcset="docs/progress-dark.svg">
<img src="docs/progress.svg" alt="146 of 150 known features tested" width="100%">
</picture>
</p>
<!-- status:end -->

Take these numbers with a grain of salt. "Known" is our own list of what the game can do, and we have surely missed things. "Tested" means an automated test passes, not that it feels like the original. Found something that is not on the list? Tell us.

See [known differences from the original](docs/differences.md) for missing features, deliberate changes and open questions. [Progress](docs/progress.md) lists the tests for each feature.

## Your ideas wanted

This is our own engine, so we can build whatever we want. Tell us what you would love to see, on [Discord](https://malura.de/go/discord?ref=re-nfsu) or as an [issue](https://github.com/maluramichael/re-nfsu/issues/new/choose). No idea is too weird.

The goal: as close to the original as we can get, with cool extras you can switch on if you like, and everything open to extend. What we are aiming for:

- **Mods**: change and extend the game without touching the engine.
- **Modern systems**: today's screens, controls and hardware.
- **Quality of life**: the small things you always missed back then.
- **Runs everywhere**: from Windows XP up to current Windows, plus Linux and macOS.

## Screenshots

<!-- gallery:start -->
<table>
<tr>
<td width="50%"><img src="docs/images/menu.jpg" alt="Main menu from the original FrontEnd packages"><br>Main menu from the original FrontEnd packages</td>
<td width="50%"><img src="docs/images/profile.jpg" alt="Driver profiles with their own save games"><br>Driver profiles with their own save games</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/race.jpg" alt="Circuit race on a wet night street"><br>Circuit race on a wet night street</td>
<td width="50%"><img src="docs/images/start.jpg" alt="Start scene: the cars roll to the line before the countdown"><br>Start scene: the cars roll to the line before the countdown</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/finish.jpg" alt="After a won race the crowd cheers at the finish line"><br>After a won race the crowd cheers at the finish line</td>
<td width="50%"><img src="docs/images/split.jpg" alt="Split screen for two players, each with their own car"><br>Split screen for two players, each with their own car</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/career.jpg" alt="Career race map with the city plan of the chosen event"><br>Career race map with the city plan of the chosen event</td>
<td width="50%"><img src="docs/images/briefing.jpg" alt="Event briefing with three difficulties"><br>Event briefing with three difficulties</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/drift.jpg" alt="Drift race with points, multiplier and leaderboard"><br>Drift race with points, multiplier and leaderboard</td>
<td width="50%"><img src="docs/images/drag.jpg" alt="Drag race with manual shifting, shift light and engine heat"><br>Drag race with manual shifting, shift light and engine heat</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/sprint.jpg" alt="Sprint through downtown with nitrous and reflections"><br>Sprint through downtown with nitrous and reflections</td>
<td width="50%"><img src="docs/images/cars.jpg" alt="Car selection with the car in 3D"><br>Car selection with the car in 3D</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/tracks.jpg" alt="Track selection with map, length and best time"><br>Track selection with map, length and best time</td>
<td width="50%"><img src="docs/images/options.jpg" alt="Race options of the quick race, kept per profile"><br>Race options of the quick race, kept per profile</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/tuning.jpg" alt="Performance upgrades per path"><br>Performance upgrades per path</td>
<td width="50%"><img src="docs/images/magazines.jpg" alt="Magazine covers earned in career mode"><br>Magazine covers earned in career mode</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/cover.jpg" alt="A magazine front page with the car you drove back then"><br>A magazine front page with the car you drove back then</td>
</tr>
</table>
<!-- gallery:end -->

The pictures are from the engine itself and show data of the original game.

## Get started

**Windows**

1. Download `re-nfsu-setup.exe` from the [latest release](https://github.com/maluramichael/re-nfsu/releases/latest) and run it.
2. Pick the folder of your installed Need for Speed Underground. The setup only reads it.
3. Start "re-nfsu" from the start menu and press Play.

Without an installer: unpack `re-nfsu-<version>-portable.zip` from the same page into a folder you can write to, start `re-nfsu-launcher.exe`, choose the game folder and press Play. Settings and saves stay in that folder. It comes with the releases after 0.6.0.

**Linux** (64-bit PC; not yet tried on a Steam Deck)

1. Download `re-nfsu-linux-x86_64.tar.gz` from the [latest release](https://github.com/maluramichael/re-nfsu/releases/latest) and unpack it.
2. Start `re-nfsu-launcher` in the unpacked folder and choose the folder of your Need for Speed Underground, a copy from a Windows PC or an installation under Wine. The engine only reads it.
3. Press Play.

**macOS** is [built from source](docs/macos.md).

**Which copy?** The engine is developed and tested with a German PC copy. Other language editions have the same files and should work, but we have not tried them: tell us which one you have.

**Something wrong?** Every start writes `nfsu.log` beside the program (after the setup in `%LOCALAPPDATA%\Programs\re-nfsu`, on Linux in the unpacked folder, on macOS see [docs/macos.md](docs/macos.md)). [Open an issue](https://github.com/maluramichael/re-nfsu/issues/new/choose), say what you did and attach that file.

The Windows version is made for Windows XP SP3 and later, including 64-bit Windows 10 and 11, and tested on Windows 11. The first milestone ran on an XP machine, the current state has not been tried there. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway". Everything else is in the [manual](docs/manual.md).

## Anonymous match report

We do this only to find problems, for example races that break off. If you tick "Send an anonymous match report" in the launcher, the host of a network race sends one small record to the lobby server when the race is over: mode, number of players, duration, ping, lost packets, how it ended, game version and system. No names, no addresses, no identifiers. It is **off unless you tick it**, and every record that is sent is written to `nfsu.log`. The [full list of fields and an example](docs/module-net.md#match-report) and the [public page](https://games.devnetik.de/match-report) say the rest.

## Documentation

| Document | What is in it |
|---|---|
| [Manual](docs/manual.md) | requirements, launcher, modes, window and settings |
| [Building](docs/building.md) | tools, command line, tests, folders |
| [Architecture](docs/architecture.md) | how the engine is built |
| [macOS](docs/macos.md), [Linux](docs/linux.md) | the native builds |
| [Guide to the original](docs/guide/README.md) | all career races, prices, unlocks, tips |
| [Progress](docs/progress.md) | feature list with its tests |
| [Index](docs/README.md) | notes per module and on the formats, mostly in German |

[NSFU-BH](https://github.com/segaboy/NSFU-BH) by segaboy is an experimental port to the board of the BootHush emulator, adapted from this engine. Built something with this? Open an issue and I will add it.

## Contributors

Everyone who helps, with testing or code, gets a place here.

AI tools are welcome, for code, texts and research. The same rules hold as without them: you have run it, you can explain it, and the code is written for this engine, not pasted from a decompiler. How to send changes: [CONTRIBUTING.md](CONTRIBUTING.md).

<!-- contributors: one <td> per person, GitHub login and what they did (code, testing, translation, research). Ask first. -->
<table>
<tr>
<td align="center"><a href="https://github.com/maluramichael"><img src="https://github.com/maluramichael.png?size=96" width="72" height="72" alt="maluramichael"><br><sub><b>maluramichael</b></sub></a><br><sub>code</sub></td>
<td align="center"><a href="https://github.com/shooter0106"><img src="https://github.com/shooter0106.png?size=96" width="72" height="72" alt="shooter0106"><br><sub><b>shooter0106</b></sub></a><br><sub>code, testing<br>(Linux, OpenGL)</sub></td>
<td align="center"><a href="docs/testing.md"><b>You?</b></a><br><sub>testing, code,<br>translation</sub></td>
</tr>
</table>

## More games

Need for Speed Underground is one of the classics we write fan engines for. You can find all of them on [games.devnetik.de](https://games.devnetik.de). The [roadmap](https://github.com/maluramichael/re-games) shows what works in which game and what is planned.

## Legal

This repository contains no code from the original executable and no game files; the banner and the screenshots show artwork of the original game. A few small tables of numbers and names that the game rules need are written into the code ([which ones](docs/architecture.md#tables-from-the-executable)). Need for Speed Underground and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them.

File formats, names and much of the game's behaviour were learned from the documentation and notes in [Caliko06/need-for-speed-underground-browser](https://github.com/Caliko06/need-for-speed-underground-browser), a browser port of the game. Licensed under Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE); foreign code and sources are listed in [THIRD_PARTY.md](THIRD_PARTY.md). Please credit Michael Malura (malura.de) when you use this code. Built on [anvil](https://github.com/maluramichael/anvil).
