# Contributing

Pull requests are welcome. This is a one-person project, so reviews happen when I have time. I would rather say no early than leave a PR hanging.

## Before you start

- **Small and focused:** one fix or feature per PR. For anything bigger than a bug fix, open an issue first so we can agree on the approach before you spend time on it.
- **Good first areas:** ports (a native Linux build is wanted, see below), bug fixes, tests, documentation. The open items are listed in [docs/progress.md](docs/progress.md).
- **Questions and ideas:** the [Discord](https://malura.de/go/discord?ref=re-nfsu) or an issue.

## What a PR needs

- It builds and the tests pass: `pwsh -File tools/build.ps1` on Windows (needs your own copy of the game in `.local/game/`, see the README), or `sh tools/build-mac.sh -t` on macOS. If you cannot run the Windows build, say so in the PR and CI will tell us.
- The Windows build stays on the XP toolset (`v141_xp`, C++17, no imports newer than XP SP3). Platform code goes behind the existing platform layer (`engine/platform`, `_win32` / `_posix` / `_sdl` files), game code stays shared.
- Names, formats and rules come from your own reading of the game files or from the sources named in `docs/`. Say where a rule comes from in a code comment.
- Docs are written in English, plain and short.

## What I cannot accept

- Game files, textures, decrypted `.efx` files or any other data from the original game.
- Code taken or decompiled from the original executable, or anything that removes copy protection. The engine runs no original code, and that stays so.
- Large tables copied out of the executable. A few small tables are already in the code ([which ones](docs/architecture.md#tables-from-the-executable)); new ones need a discussion first.

## License

By sending a PR you agree that your contribution is licensed under Apache-2.0, like the rest of the repository ([LICENSE](LICENSE)). Your name stays in the git history.

## Linux

The engine's platform layer already has a POSIX and SDL2 side and the graphics run through an OpenGL 4.1 backend on macOS ([docs/macos.md](docs/macos.md), written in German). A Linux build has not been tried yet, so there is no supported target. A PR that adds one (a `tools/build-linux.sh` next to `tools/build-mac.sh`, fixes for what clang or gcc on Linux complains about, a CI job) is exactly the kind of contribution I am looking for.
