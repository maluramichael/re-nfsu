# For coding agents

re-nfsu is an unofficial fan-made engine for Need for Speed Underground (PC, 2003), written from scratch in C++17. It reads the data files of the player's own installation and has to behave like the original game. It runs down to Windows XP, and builds on macOS and Linux. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

The starting knowledge about formats, names and behaviour comes from the browser port by Caliko06 ([nfsu-browser](https://github.com/Caliko06/need-for-speed-underground-browser), commit `78f6fc3`). Plan: [docs/xp-build.md](docs/xp-build.md). Index of all documents: [docs/README.md](docs/README.md).

## Hard limits

- Never add game files, textures, decrypted `.efx` files, original programs, memory dumps or decompiler output, also not renamed or translated line by line. Nothing about removing SafeDisc. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write down in words what it does, and write new code from that, in the structure of this engine. Name the program and address as the source, for example `Speed.exe 1.4, 0x42a860`.
- Caliko06's browser port: read it and write our own code, name the source (file and section) in a code comment or in `docs/`. Take no code from it and run nothing from it that you have not read.
- Whole tables from the original executable (more than about 16 values) are an open question of the content check. Do not add new ones without asking the maintainer.
- Never check in credentials, machine names, user paths or internal addresses. Everything checked in is public, also this file, `docs/` and the whole history. `.gitignore` covers `.local/`, `*.exe` and `*.bin`; run `git status` before every commit. What must not go out stays below `.local/`.
- Never download the game or ask for a download. Without game data, work with the tests that need none.
- Do not invent how the original behaves. Look in `docs/` ([docs/guide](docs/guide/README.md) for how the game plays), measure, or ask your user. Mark what is a guess as a guess, in the code comment and in the pull request.
- Do not claim a test, a race or a screenshot you did not run. Say what is untested.
- Do not open issues or pull requests without your user having read them.

## Build and test

| System | Command |
|---|---|
| Windows | `uv run --no-project python -I tools/build.py` (CMake, Visual Studio 2022, `-A Win32 -T v141_xp`) builds to `.local/bin/nfsu.exe` and `.local/bin/nfsu_test.exe`, then runs the tests |
| macOS | `sh tools/build-mac.sh [-t] [-a]` (clang, SDL2, OpenGL, arm64); `-a` installs `NFSU.app` to `/Applications` ([docs/macos.md](docs/macos.md)) |
| Linux | `sh tools/build-linux.sh [-t]` (gcc or clang, SDL2, OpenGL), without a screen under `xvfb-run -a` ([docs/linux.md](docs/linux.md)) |
| Linux download | `uv run --no-project python -I tools/linux_package.py build`, then `try` (Docker, [docs/linux.md](docs/linux.md#the-download)) |
| All tests | `uv run --no-project python -I tools/test.py [-j N] [name]`, each case in a process of its own, half the cores ([docs/building.md](docs/building.md#tests)) |
| One test | `.local/bin/nfsu_test.exe .local/game [name]` |
| Tests of a change | `uv run --no-project python -I tools/affected.py` lists the cases your change can break, each with its reason; `--run` builds and runs them (`--explain <case>`, `--full`; how it chooses: the head of [tools/affected.py](tools/affected.py)) |
| Before a pull request | `uv run --no-project python -I tools/check.py` (macOS and Linux: `sh tools/check.sh`) and `uv run --no-project python -I tools/check_files.py` |

- Before it compiles, `tools/check_names.py` refuses two types with the same name in `engine/`, and names of Direct3D or OpenGL outside the backends of the renderer ([docs/render-backends.md](docs/render-backends.md)).
- The test program puts itself into a job object with 4 GB per process (`NFSU_TEST_MEM_MB`, 0 turns it off). Unattended agent runs take at most 1 GB (`NFSU_TEST_MEM_MB=1024`).
- Game data lie in `.local/game/`, a copy of your user's installation. Work trees use the one of the main work tree (`git rev-parse --git-common-dir`).
- Tests that need game data skip themselves without it, so "passed" with many skipped cases says little: report the number of skipped cases. The full run with data drives whole races and careers: about 3 minutes with `tools/test.py` on a Mac or a Windows PC, in one process several times as long. Run the tests of your module first, one run per work tree at a time.
- Tests and starts run in the background and without sound: `NFSU_BACKGROUND=1`, on macOS also `SDL_AUDIODRIVER=dummy` and `-background -mute`.

See a change without opening a window (needs game data):

```
.local/bin/nfsu.exe -data <game folder> -mode race -track 1001 -autodrive -shot picture.bmp -shot-at 12 -fixed-dt 0.0333
.local/bin/nfsu.exe -data <game folder> -mode menu -keys accept -shot picture.bmp -shot-at 6
```

Look at the picture before you say it is right.

## Questions about the original game

What does race 47 unlock, what does a level 2 turbo cost, how many style points for the Vortex car, where is the shortcut in Olympic Square: look in [docs/guide](docs/guide/README.md) first, before you search the web or ask. It has all 112 career races, prices, unlocks and tips, put together from the game files and five guides. Facts marked E come from the game files. The other letters are players' reports: good for how it feels, but check them in the data before you build a rule from them.

## Where things are

| Folder | |
|---|---|
| `engine/core`, `engine/assets`, `engine/platform`, `engine/gfx` | bytes and maths, readers for the game files, window and input, renderers |
| `engine/scene`, `engine/physics`, `engine/game` | city, cars, cameras; vehicle dynamics; race rules, AI, career |
| `engine/frontend`, `engine/hud`, `engine/audio`, `engine/media`, `engine/fx` | menus, race HUD, sound, movies, effects |
| `app/`, `launcher/`, `setup/`, `winui/` | the game's executable, launcher, installer |
| `tests/` | `test_<module>.cpp`, `NFSU_TEST(name)`, with game data `NFSU_TEST_DATA(name)` |

Layers and data flow: [docs/architecture.md](docs/architecture.md). Every option of `nfsu.exe`: [docs/xp-build.md](docs/xp-build.md#nfsuexe). What works and what is missing: [docs/progress.md](docs/progress.md). Tools are in `tools/`, see [docs/building.md](docs/building.md).

## Code quality

Write code like an experienced engine programmer: simple, direct, easy to follow from top to bottom. Leave every place you work in a little cleaner than you found it. This holds for code that was there before you too.

Read these two before larger work, they hold for all our game engines: [50 C++ mistakes and how to avoid them](https://github.com/maluramichael/anvil/blob/master/docs/cpp-rules.md) and [clean code](https://github.com/maluramichael/anvil/blob/master/docs/clean-code.md) (structure, managers, ECS, call chains, comments). The short form:

Before you write:

- Search for what you need first. If a helper, type or constant exists, use it. If it nearly fits, extend it, and check all its callers.
- Read the whole function you change and who calls it. Fix the cause where it is, not the symptom in one caller.

While you write:

- The simplest thing that works. No layers, options or interfaces for a need nobody has yet.
- One function, one job: at most 60 lines, 4 parameters and 3 levels of nesting. Return early instead of nesting deeper. Split along real steps: a plain sequence in one place reads better than ten helpers that are each called once.
- Make state and data flow visible: pass in what a function needs, `const` where nothing changes, no mutable globals. Keep calculation apart from drawing, files and input.
- Names say what a thing is, with its unit where that matters. Numbers with a meaning get a named constant in one place, with their source.
- A comment says only what the code cannot: a trap, a reason, the source of a fact, an oddity of the original. Never what the next line does. Comments get old, so read the code itself, and change or delete the comment together with the code. No commented-out code, no unused code.
- A variable earns its line when it names something new, is used more than once or is expensive. No leftovers in the diff.
- Name a class after what it does, not `Manager`, `Helper` or `Util`. No chains like `a->b()->c()->d()`: pass in what is needed.
- Measure before you make something faster, and write the numbers in the pull request.

When you see one of these in code you touch, clean it up:

| You see | Do |
|---|---|
| the same logic or value in two places | make it one function or constant that both use. Code that only looks alike but changes for different reasons stays apart |
| a `.cpp` over 800 or a header over 300 lines | do not let it grow: put new code in a file of its own, and move out the part you work on. Split by topic, not by line count |
| a function that does several things | split it into named steps |
| code in the wrong layer | move it down, or behind an interface ([docs/architecture.md](docs/architecture.md#layers)) |
| dead code, wrong comments, misleading names | delete or correct them |

C++17 in this project:

- Every resource has one owner that frees it in its destructor. Values and `std::vector` first, then `std::unique_ptr` with `std::make_unique`, `std::shared_ptr` only when several owners really share it. No `new`, `delete` or `malloc`. A raw pointer or reference never owns.
- Write classes that need no destructor, copy or move functions of their own. A class that wraps a handle defines or deletes all five.
- Give every member and variable a value where it is declared. Use `enum class` or a struct with named fields instead of a bare `true` or `false` in a call.
- A missing value is `std::optional`, not -1 or an empty string. Broken data throws an exception with a message that names the file. Put `[[nodiscard]]` on new functions whose result must not be ignored.
- `std::string_view` and `ByteView` own nothing: take them as parameters, do not store them or return one to a local or temporary object.
- Game files are untrusted input. Read them through `ByteView` (`engine/core/bytes.h`), which checks the range, never by casting a pointer. Check counts and offsets before you allocate or loop.
- Files go through `engine/core/file.h`, time through `engine/core/frame_clock.h`. Add up time in `double` or whole ticks, not in `float`.
- `static_cast` where a conversion is meant, no C casts. Warnings are errors, with MSVC and with clang: fix the cause, do not silence them.

Races are the same bit for bit on every system, and small things break that ([why](docs/race/same-on-all-platforms.md)). In `engine/game`, `engine/physics` and `engine/autopilot`:

- Angle functions come from `engine/core/sim_math.h`, never from `std::`. No fast-math, no reordering of float expressions "because it is the same".
- Random numbers come from the seeded generator (`engine/core/xorshift.h`), never from `std::rand`, `std::random_device` or the clock.
- No result may depend on the order of an `unordered_map` or `unordered_set`, on pointer values or on the order of threads. Threads write to a place of their own, as in `engine/autopilot/parallel.h`.

Windows XP: the build uses `/Zc:threadSafeInit-`, so a `static` variable inside a function is not safe when two threads reach it first. Set it up before the threads start. `std::shared_mutex` needs functions XP does not have.

How far to go:

- Clean up what your task touches. Anything larger or elsewhere: do not start it on the side. Tell your user what you found (file, line, proposal) and suggest a pull request of its own.
- A clean-up changes no behaviour, and races stay bit for bit the same. It gets its own commit, apart from the feature or fix, with the tests run before and after. If no test covers the place, write one first or leave it and say so.
- Odd-looking code may copy an oddity of the original. If a comment or a document names a source for it, keep the behaviour.

Changed a lot? Then look for regressions before you call it done:

- A new reader of a file format gets a case in `tests/test_broken_files.cpp`. It damages files on purpose, the only allowed answers are success or an exception.
- Run the tests of the modules you changed and of those that use them, and compare with the state before your change. A test that passed before and fails now is yours to fix, not to adapt or skip.
- Try `tools/sauber.py`. It lists long files, duplicates, wrong layers and commented-out code in seconds, without a build or game data. It is a hint, not a gate: fix what makes sense in the code you touched, old findings elsewhere can stay. `git add` new files first; the messages are in German.

```
uv run --no-project python -I tools/sauber.py --only text --files <your files>   # findings in your files
uv run --no-project python -I tools/sauber.py --only text --gate                 # only what got worse than before
```

## Conventions the compiler does not tell you

- Everything others see is in English: code, names, comments, commits, branches, issues, pull requests, reviews, documents, messages to other developers and their agents. Older German comments are translated when you change the code next to them. What you talk about with your own user is up to you.
- The original behaviour is the default or stays selectable. An improvement is an option.
- A run plays in the language of the copy, hidden runs too. Pictures and videos for the public pass `-language English`, and tests that read texts load `English.bin`.
- A new switch or setting gets its control in `launcher/nfsu_launcher.cpp` in the same commit; `tests/test_launcher.cpp` fails otherwise.
- Common code of the sister projects comes from [anvil](https://github.com/maluramichael/anvil) (FetchContent, a fixed tag in `CMakeLists.txt`). Change it there, never as a copy here.
- Windows XP has to keep working: 32 bit, `v141_xp`, C++17, no newer imports (`tools/xp_check.py`). Platform code goes behind `engine/platform` (`_win32`, `_posix`, `_sdl` files).
- Races run bit for bit the same on Windows, macOS and Linux ([docs/race/same-on-all-platforms.md](docs/race/same-on-all-platforms.md)).
- Python only through `uv run --no-project python -I`.
- Linear history: no merge commits, rebase your branch. The one exception is a contributor's pull request: its commits keep their SHAs, and if `master` moved on, `master` is merged into the pull request's branch. Stage your own files by path.
- Documents in `docs/` are in English, plain and short, without em-dashes. `docs/progress.*` and the status block in the README are generated, do not edit them.
- The gallery comes from `tools/shots.py` and `docs/images/shots.txt`. Take it again before you push a change that can be seen.
- README, LICENSE and NOTICE are in English. License Apache-2.0 (the unchanged text in `LICENSE`), copyright and the request to name the author in `NOTICE`. The README keeps the badges under its title.
- One topic per pull request. Clean-up of the code you touch belongs to it as its own commit, other clean-up does not ([Code quality](#code-quality)). Fill in the template, with screenshots when something can be seen.
