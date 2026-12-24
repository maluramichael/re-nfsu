# re-nfsu

Eigene Engine für Need for Speed Underground (PC, 2003) in C++, läuft bis hinunter auf Windows XP. Sie liest die Original-Spieldaten und baut das Spiel nach. Grundlage ist das Wissen aus dem Browser-Port von Caliko06 (Formate, Namen, Abläufe). Plan: `docs/xp-build.md`, Index aller Dokus: `docs/README.md`.

Lokales (Rechner, Pfade, Board, Testrechner, gemeinsames Handbuch) steht in `CLAUDE.local.md`, die nicht eingecheckt wird.

## Regeln

- Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Gerade History: keine Merge-Commits, Zweige vorher rebasen. Pushen erst nach einer großen Welle, nicht jeden Commit.
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Zugangsdaten, Rechnernamen, Benutzerpfade, interne Adressen. `.gitignore` deckt das ab (`.local/`, `*.exe`, `*.bin`), vor jedem Commit `git status` prüfen.
- Caliko06 (nfsu-browser, Commit `78f6fc3`): lesen und nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen (Datei und Abschnitt). Kein Code daraus übernehmen, nichts daraus ausführen, ohne es gelesen zu haben.
- Docs in `docs/` auf Englisch, keine Em-Dashes.
- Python nur über `uv run --no-project python -I`.

## Pfade

| | |
|---|---|
| Engine | `engine/` (Bibliothek: `core`, `assets`, `platform`, `gfx`), `app/` (nfsu.exe), `tests/` |
| Bauen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/nfsu.exe` und `.local/bin/nfsu_test.exe`, danach läuft der Test. Vorher prüft `tools/check-names.ps1` doppelte Typnamen in `engine/`; der Test steckt sich in ein Job Object mit 4 GB je Prozess (`NFSU_TEST_MEM_MB`, 0 schaltet ab), Agent-Läufe höchstens 1 GB (`NFSU_TEST_MEM_MB=1024`) |
| Bauen (Mac) | `sh tools/build-mac.sh [-t] [-a]` (clang, SDL2, OpenGL 4.1, arm64) → `.local/build-mac/app/nfsu`, `-a` installs `NFSU.app` to `/Applications`, Doku `docs/macos.md`; Tests und Starts im Hintergrund und ohne Ton (`SDL_AUDIODRIVER=dummy`, `-background -mute`) |
| Bauen (Linux) | `sh tools/build-linux.sh [-t]` (gcc/clang, SDL2, OpenGL) → `.local/build-linux/app/nfsu`, Doku `docs/linux.md`; ohne Bildschirm unter `xvfb-run -a` |
| Test | `.local/bin/nfsu_test.exe .local/game` (Chunks, JDLZ, Texturen, Solids auf echten Dateien) |
| Spieldaten lokal | `.local/game/` (Kopie der eigenen Installation, gitignored), Worktrees nehmen die des Hauptarbeitsbaums (`git rev-parse --git-common-dir`) |

## Öffentlichkeit

- Alles Eingecheckte ist öffentlich, auch `CLAUDE.md`, `docs/` und die ganze History. Nie Zugangsdaten, Tokens, Seriennummern, Rechnernamen oder lokale Pfade. Was nicht raus soll, liegt unter `.local/` oder in `CLAUDE.local.md`.
- README, LICENSE und NOTICE englisch. Lizenz Apache-2.0 (unveränderter Text in LICENSE), Copyright und Bitte um Nennung des Autors in NOTICE; Gemeinsamer Code kommt aus anvil (FetchContent, fester Tag in `CMakeLists.txt`), Änderungen dort, nie als Kopie hier. README unter dem Titel mit den zwei Badges und dem Apache-2.0-Badge. `docs/` ist ebenfalls englisch.
- Keine Spieldaten, Texturen, entschlüsselten `.efx` und nichts zur SafeDisc-Entfernung einchecken. Bildschirmfotos des eigenen Nachbaus gehören nach `docs/images/` (JPEG, in der README verlinkt); die Galerie erzeugt `tools/shots.ps1` aus `docs/images/shots.txt`, vor einem Push mit sichtbaren Änderungen neu aufnehmen. Ganze Tabellen aus der Exe (mehr als etwa 16 Werte) sind ein offener Punkt der Inhaltsprüfung; neue nicht ohne Rückfrage hinzufügen.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
