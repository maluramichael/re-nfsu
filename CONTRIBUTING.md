# Contributing

re-nfsu is an unofficial fan project, and everyone who likes the game can help. You do not have to write code. Driving a race and telling us what is off is the most useful thing right now: [docs/testing.md](docs/testing.md).

**Tell us which language your copy has.** The engine plays in the language of your copy, and we cannot try every release of the game. A copy that does not start, a missing text, a broken character: tell us.

**Screenshots always help**, in every issue and every pull request. Best are two of the same spot: the original and ours. A short clip is even better for driving and camera.

## The one rule

The code you bring is your own. How you find out what the original does is up to you: play it, measure it, read the data files, take your own EXE apart in Ghidra. Then write it for this engine yourself, in your own words and with its own structure. Pasted decompiler output, also with nicer names, cannot be merged, and neither can game files or an original EXE or DLL.

## Before you start

- **Small fix:** just open a pull request.
- **Anything larger:** open an issue first and say what you plan. That saves you from building something that is already in progress.
- **Looking for something?** See the [open issues](https://github.com/maluramichael/re-nfsu/issues) and the list of what works and what is missing in [docs/progress.md](docs/progress.md).
- **How does the original play?** What unlocks where, what costs what, how a race goes: [docs/guide](docs/guide/README.md).
- **Questions and ideas:** the [Discord](https://malura.de/go/discord?ref=re-nfsu) or an issue.

## What matters to us

1. It behaves like the original. Improvements are welcome as an option, and the original behaviour stays available.
2. We can see how you know. "The countdown is 3 seconds, counted in the video" can be checked, "feels better" cannot.
3. One topic per pull request. Three small ones are merged sooner than one large one.

## How to build and test

[docs/building.md](docs/building.md) for Windows, [docs/macos.md](docs/macos.md) for the Mac, [docs/linux.md](docs/linux.md) for Linux. Tests that need the game files skip themselves when you have none, and GitHub runs the others for you. We run the tests with game data before merging.

A bug fix or a new behaviour comes with a test when it can be tested. Code follows `.clang-format`, code comments, commit messages and documents are in English. The Windows build stays on the XP toolset (`v141_xp`, C++17, no imports newer than XP SP3); platform code goes behind `engine/platform`, game code stays shared.

Leave the code you touch a little cleaner than you found it: no copies of the same logic, no files that keep growing. How we do that is in [AGENTS.md](AGENTS.md#code-quality), for people and for AI agents. If you see something bigger that needs a clean-up, open an issue or a pull request of its own.

## What we need in a pull request

- what changes, and why
- how the original does it, and where you know that from
- what you tested: race or menu, system, language of your copy
- screenshots before and after, or a clip, whenever something can be seen
- confirmation that you wrote the code yourself and no game files are in it

The template asks for these. If you do not know something, write that. We would rather help than guess.

## What we cannot accept

- Game files, textures, decrypted `.efx` files or any other data of the original game.
- Code taken or decompiled from the original executable, or anything that removes copy protection. The engine runs no original code, and that stays so.
- Large tables copied out of the executable. A few small tables are already in the code ([which ones](docs/architecture.md#tables-from-the-executable)); new ones need a discussion first.

## AI tools

Welcome. You are still the author: you have run it, you can explain it, and it is written for this engine, not decompiler output passed through. Tell us which parts you did not test.

## What happens then

GitHub builds your change and checks that no game files are in it. Then someone reads it, drives the spot and either merges it or says exactly what is missing. This is a small project, so a review takes when there is time. Your work is released under the [Apache-2.0 license](LICENSE), and you get a place with your avatar in the README if you like.
