# re-nfsu

Eigene Engine für Need for Speed Underground (PC, 2003) in C++, nur für Windows XP (XP-Testrechner). Sie liest die Original-Spieldaten und baut das Spiel nach. Grundlage ist das Wissen aus dem Browser-Port von Caliko06 (Formate, Namen, Abläufe). Plan und Stand: `docs/xp-build.md`. Tickets: Kanboard-Board "RE NFSU" (Karte #3253).

## Regeln

- Repo auf eigener Server und GitHub (`maluramichael/re-nfsu`, öffentlich): `origin` hat zwei Push-Adressen, eigener Server zuerst, dann GitHub, ein `git push` liefert an beide aus (der Autor, 05.12.2026). Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Pushen erst am Ende einer Karte, nicht jeden Commit. Kein Force-Push mehr (der einmalige nach dem Umschreiben der History, Karte 3341, ist gelaufen).
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Zugangsdaten. `.gitignore` deckt das ab (`.local/`, `*.exe`, `*.bin`), vor jedem Commit `git status` prüfen.
- Caliko06 (`../_extern/nfsu-browser`, Commit `78f6fc3`): lesen und nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen (Datei und Abschnitt). Nichts aus dem Klon ausführen, ohne es gelesen zu haben.
- Docs in `docs/` auf Deutsch, echte Umlaute, keine Em-Dashes.
- Python nur über `uv run --no-project python -I`.
- Fallen auf Build-Rechner: Bash läuft über einen rtk-Hook, der Backslashes in Strings auswertet (`\b` wird Steuerzeichen, `\\$f` geht verloren). Pfade mit Vorwärtsschrägstrichen schreiben (auch für XP-Testrechner-Pfade, xpctl nimmt `C:/Games/...`) oder Dateien mit dem Write-Werkzeug anlegen.

## Pfade

| | |
|---|---|
| Engine | `engine/` (Bibliothek: `core`, `assets`, `platform`, `gfx`), `app/` (nfsu.exe), `tests/` |
| Bauen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/nfsu.exe` und `.local/bin/nfsu_test.exe`, danach läuft der Test. Vorher prüft `tools/check-names.ps1` doppelte Typnamen in `engine/`; der Test steckt sich in ein Job Object mit 4 GB je Prozess (`NFSU_TEST_MEM_MB`, 0 schaltet ab), Agent-Läufe höchstens 1 GB (`NFSU_TEST_MEM_MB=1024`, der Test kommt damit aus, Handbuch 18) |
| Test | `.local/bin/nfsu_test.exe .local/game` (Chunks, JDLZ, Texturen, Solids auf echten Dateien) |
| Auf XP-Testrechner starten | `pwsh -File tools/run-xp.ps1` (holt das xpctl-Lock, legt die Exe ins Spielverzeichnis, Screenshot, räumt ab; Angaben aus `.local/machine.json`) |
| Rechnerangaben | `.local/machine.json` (gitignored, Vorlage `tools/machine.example.json`): xpctl-Pfad `xpctl.py`, XP-Testrechner `192.0.2.1`, Lock `lokal`, Spielverzeichnis `C:/Games/NFS Underground`, Bilderordner. Gelesen über `tools/machine.ps1` |
| Spieldaten lokal | `.local/game/` (Teilkopie von XP-Testrechner `C:/Games/NFS Underground`, gitignored), Worktrees nehmen die des Hauptarbeitsbaums (`git rev-parse --git-common-dir`) |
| Spieldaten holen | `pwsh -File tools/fetch-game.ps1` (alle fehlenden Dateien) oder einzeln `pwsh -File tools/XP-Testrechner.ps1 get "C:/Games/NFS Underground/<pfad>" .local/game/<pfad>` |
| Screenshots | `~/.claude/screenshots/re-nfsu/3253/` |

XP-Testrechner teilen sich mehrere Sessions und der Autor: vor jedem Start `xpctl.py --host 192.0.2.1 lock lokal --minutes <n>`, danach `unlock`. Exit 1 heißt belegt: offline weiterarbeiten.

## Öffentlichkeit

- Alles Eingecheckte ist öffentlich, auch `CLAUDE.md`, `docs/handover.md` und die ganze History (der Autor, 05.12.2026: normale History statt Snapshots, interne Angaben wie Rechnernamen, Pfade und Kartennummern dürfen drin stehen). Nie Zugangsdaten, Tokens, Seriennummern. Was nicht raus soll, liegt unter `.local/`.
- Die History ist am 05.12.2026 per `git filter-repo` bereinigt: SafeDisc-Analyse, Speicherabbilder, Hook-DLL, Ghidra-Skripte und Exe-Tabellen der Phase vom 28. bis 30.11. sind entfernt. Sicherung des alten Stands nur lokal: `.local/re-nfsu-vor-filter-repo-20261205.bundle`.
- README, LICENSE und NOTICE englisch. Lizenz Apache-2.0 (unveränderter Text in LICENSE), Copyright und Bitte um Nennung von Michael Malura in NOTICE (Karte 3637); `common/` behält seine MIT-Kopfzeilen (Playbook-Kopie, nie im Projekt ändern). README ohne Claude, unter dem Titel die zwei Badges und das Apache-2.0-Badge. `docs/` bleibt deutsch.
- Kein Code aus dem Caliko06-Klon übernehmen (nur Wissen, Herkunft nennen). Keine Spieldaten, Texturen, entschlüsselten `.efx` und nichts zur SafeDisc-Entfernung einchecken. Bildschirmfotos des eigenen Nachbaus gehören nach `docs/images/` (JPEG, in der README verlinkt, der Autor, 02.12.2026); die Galerie erzeugt `tools/shots.ps1` aus `docs/images/shots.txt`, vor einem Push mit sichtbaren Änderungen neu aufnehmen. Ganze Tabellen aus der Exe (mehr als etwa 16 Werte) sind ein offener Punkt der Inhaltsprüfung vom 30.11.2026; neue nicht ohne Rückfrage hinzufügen.

## Playbook (gemeinsames Handbuch aller re-Projekte)

Gemeinsames Handbuch und Vorlagen für alle re-Projekte: `../re/re-playbook` (`HANDBUCH.md`, `templates/`). Es ist die Quelle der Wahrheit für Renderer, Auflösung und Skalierung, Fenster und Alt+Enter, Maus, Launcher, Installer, CI, Icons, Hintergrundmodus, Tests, Orakel und Filme. Vor Arbeit an so einem Thema den Abschnitt lesen: `pwsh -File ../re/re-playbook/tools/handbuch.ps1 <Nummer oder Stichwort>` (ohne Argument die Abschnittsliste). Etwas Grundsätzliches, das besser gelöst ist als im Handbuch, als Datei nach `../re/re-playbook/.inbox/` legen (`<JJJJMMTT-HHMM>-<projekt>-<thema>.md`: was, wo gebaut mit Commit, warum, offen). Die Session `playbook` ordnet es ein und meldet Widersprüche.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
