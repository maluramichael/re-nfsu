# re-nfsu

Eigene Engine für Need for Speed Underground (PC, 2003) in C++, nur für Windows XP (usagi). Sie liest die Original-Spieldaten und baut das Spiel nach. Grundlage ist das Wissen aus dem Browser-Port von Caliko06 (Formate, Namen, Abläufe). Plan und Stand: `docs/xp-build.md`. Tickets: Kanboard-Board "RE NFSU" (Karte #3253).

## Regeln

- Repo auf vault und GitHub (`maluramichael/re-nfsu`, öffentlich): `origin` hat zwei Push-Adressen, vault zuerst, dann GitHub, ein `git push` liefert an beide aus (Michael, 05.12.2026). Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Pushen erst am Ende einer Karte, nicht jeden Commit. Kein Force-Push mehr (der einmalige nach dem Umschreiben der History, Karte 3341, ist gelaufen).
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Zugangsdaten. `.gitignore` deckt das ab (`.local/`, `*.exe`, `*.bin`), vor jedem Commit `git status` prüfen.
- Caliko06 (`D:/development/projects/_extern/nfsu-browser`, Commit `78f6fc3`): lesen und nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen (Datei und Abschnitt). Nichts aus dem Klon ausführen, ohne es gelesen zu haben.
- Docs in `docs/` auf Deutsch, echte Umlaute, keine Em-Dashes.
- Python nur über `uv run --no-project python -I`.
- Fallen auf beast: Bash läuft über einen rtk-Hook, der Backslashes in Strings auswertet (`\b` wird Steuerzeichen, `\\$f` geht verloren). Pfade mit Vorwärtsschrägstrichen schreiben (auch für usagi-Pfade, xpctl nimmt `C:/Games/...`) oder Dateien mit dem Write-Werkzeug anlegen.

## Pfade

| | |
|---|---|
| Engine | `engine/` (Bibliothek: `core`, `assets`, `platform`, `gfx`), `app/` (nfsu.exe), `tests/` |
| Bauen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/nfsu.exe` und `.local/bin/nfsu_test.exe`, danach läuft der Test |
| Test | `.local/bin/nfsu_test.exe .local/game` (Chunks, JDLZ, Texturen, Solids auf echten Dateien) |
| Auf usagi starten | `pwsh -File tools/run-xp.ps1` (holt das xpctl-Lock, legt die Exe ins Spielverzeichnis, Screenshot, räumt ab; Angaben aus `.local/machine.json`) |
| Rechnerangaben | `.local/machine.json` (gitignored, Vorlage `tools/machine.example.json`): xpctl-Pfad `D:/development/projects/homelab/xpctl/client/xpctl.py`, usagi `192.168.2.20`, Lock `private-re-nfsu`, Spielverzeichnis `C:/Games/NFS Underground`, Bilderordner. Gelesen über `tools/machine.ps1` |
| Spieldaten lokal | `.local/game/` (Teilkopie von usagi `C:/Games/NFS Underground`, gitignored), Worktrees nehmen die des Hauptarbeitsbaums (`git rev-parse --git-common-dir`) |
| Spieldaten holen | `pwsh -File tools/fetch-game.ps1` (alle fehlenden Dateien) oder einzeln `pwsh -File D:/development/projects/games/xp-gamefixes/tools/usagi.ps1 get "C:/Games/NFS Underground/<pfad>" .local/game/<pfad>` |
| Screenshots | `~/.claude/screenshots/re-nfsu/3253/` |

usagi teilen sich mehrere Sessions und Michael: vor jedem Start `xpctl.py --host 192.168.2.20 lock private-re-nfsu --minutes <n>`, danach `unlock`. Exit 1 heißt belegt: offline weiterarbeiten.

## Öffentlichkeit

- Alles Eingecheckte ist öffentlich, auch `CLAUDE.md`, `docs/handover.md` und die ganze History (Michael, 05.12.2026: normale History statt Snapshots, interne Angaben wie Rechnernamen, Pfade und Kartennummern dürfen drin stehen). Nie Zugangsdaten, Tokens, Seriennummern. Was nicht raus soll, liegt unter `.local/`.
- Die History ist am 05.12.2026 per `git filter-repo` bereinigt: SafeDisc-Analyse, Speicherabbilder, Hook-DLL, Ghidra-Skripte und Exe-Tabellen der Phase vom 28. bis 30.11. sind entfernt. Sicherung des alten Stands nur lokal: `.local/re-nfsu-vor-filter-repo-20261205.bundle`.
- README und LICENSE (MIT, Michael Malura) englisch; README ohne Claude, mit den zwei Badges unter dem Titel. `docs/` bleibt deutsch.
- Kein Code aus dem Caliko06-Klon übernehmen (nur Wissen, Herkunft nennen). Keine Spieldaten, Texturen, entschlüsselten `.efx` und nichts zur SafeDisc-Entfernung einchecken. Bildschirmfotos des eigenen Nachbaus gehören nach `docs/screenshots/` (JPEG, in der README verlinkt, Michael, 02.12.2026). Ganze Tabellen aus der Exe (mehr als etwa 16 Werte) sind ein offener Punkt der Inhaltsprüfung vom 30.11.2026; neue nicht ohne Rückfrage hinzufügen.
