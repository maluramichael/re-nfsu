# re-nfsu

Eigene Engine für Need for Speed Underground (PC, 2003) in C++, nur für Windows XP (XP-Testrechner). Sie liest die Original-Spieldaten und baut das Spiel nach. Grundlage ist das Wissen aus dem Browser-Port von Caliko06 (Formate, Namen, Abläufe). Plan und Stand: `docs/xp-build.md`. Tickets: Kanboard-Board "RE NFSU" (Karte #3253).

## Regeln

- Privates Repo auf eigener Server (`git@eigener Server:maluramichael/re-nfsu.git`), Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`), pushen nach eigener Server ist Auslieferung. Nie öffentlich machen (kein GitHub, kein Release, keine ZIP nach außen): Das Wissen stammt aus einem Repo ohne Lizenz.
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Zugangsdaten. `.gitignore` deckt das ab (`.local/`, `*.exe`, `*.bin`), vor jedem Commit `git status` prüfen.
- Caliko06 (`../_extern/nfsu-browser`, Commit `78f6fc3`): lesen und nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen (Datei und Abschnitt). Nichts aus dem Klon ausführen, ohne es gelesen zu haben.
- Docs in `docs/` auf Deutsch, echte Umlaute, keine Em-Dashes.
- Python nur über `uv run --no-project python -I`.
- Fallen auf Build-Rechner: Bash läuft über einen rtk-Hook, der Backslashes in Strings auswertet (`\b` wird Steuerzeichen, `\\$f` geht verloren). Pfade mit Vorwärtsschrägstrichen schreiben (auch für XP-Testrechner-Pfade, xpctl nimmt `C:/Games/...`) oder Dateien mit dem Write-Werkzeug anlegen.

## Pfade

| | |
|---|---|
| Engine | `engine/` (Bibliothek: `core`, `assets`, `platform`, `gfx`), `app/` (nfsu.exe), `tests/` |
| Bauen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/nfsu.exe` und `.local/bin/nfsu_test.exe`, danach läuft der Test |
| Test | `.local/bin/nfsu_test.exe .local/game` (Chunks, JDLZ, Texturen, Solids auf echten Dateien) |
| Auf XP-Testrechner starten | `pwsh -File tools/run-XP-Testrechner.ps1` (holt das xpctl-Lock, legt die Exe ins Spielverzeichnis, Screenshot, räumt ab) |
| Spieldaten lokal | `.local/game/` (Teilkopie von XP-Testrechner `C:/Games/NFS Underground`, gitignored) |
| Spieldaten holen | `pwsh -File tools/XP-Testrechner.ps1 get "C:/Games/NFS Underground/<pfad>" .local/game/<pfad>` |
| Screenshots | `~/.claude/screenshots/re-nfsu/3253/` |

XP-Testrechner teilen sich mehrere Sessions und der Autor: vor jedem Start `xpctl.py --host 192.0.2.1 lock lokal --minutes <n>`, danach `unlock`. Exit 1 heißt belegt: offline weiterarbeiten.
