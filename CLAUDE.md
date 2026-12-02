# re-nfsu

Eigene Engine für Need for Speed Underground (PC, 2003) in C++, nur für Windows XP (XP-Testrechner). Sie liest die Original-Spieldaten und baut das Spiel nach. Grundlage ist das Wissen aus dem Browser-Port von Caliko06 (Formate, Namen, Abläufe). Plan und Stand: `docs/xp-build.md`. Tickets: Kanboard-Board "RE NFSU" (Karte #3253).

## Regeln

- Privates Repo auf eigener Server (`git@eigener Server:maluramichael/re-nfsu.git`), Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`), pushen nach eigener Server ist Auslieferung. Öffentlich nur über `tools/publish-public.ps1` (der Autor, 30.11.2026), siehe "Öffentliche Fassung"; kein direkter Push nach GitHub, kein Release, keine ZIP nach außen.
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
| Auf XP-Testrechner starten | `pwsh -File tools/run-xp.ps1` (holt das xpctl-Lock, legt die Exe ins Spielverzeichnis, Screenshot, räumt ab; Angaben aus `.local/machine.json`) |
| Rechnerangaben | `.local/machine.json` (gitignored, Vorlage `tools/machine.example.json`): xpctl-Pfad `xpctl.py`, XP-Testrechner `192.0.2.1`, Lock `lokal`, Spielverzeichnis `C:/Games/NFS Underground`, Bilderordner, Identität für GitHub-Snapshots. Gelesen über `tools/machine.ps1` |
| Spieldaten lokal | `.local/game/` (Teilkopie von XP-Testrechner `C:/Games/NFS Underground`, gitignored), Worktrees nehmen die des Hauptarbeitsbaums (`git rev-parse --git-common-dir`) |
| Spieldaten holen | `pwsh -File tools/fetch-game.ps1` (alle fehlenden Dateien) oder einzeln `pwsh -File tools/XP-Testrechner.ps1 get "C:/Games/NFS Underground/<pfad>" .local/game/<pfad>` |
| Screenshots | `~/.claude/screenshots/re-nfsu/3253/` |

XP-Testrechner teilen sich mehrere Sessions und der Autor: vor jedem Start `xpctl.py --host 192.0.2.1 lock lokal --minutes <n>`, danach `unlock`. Exit 1 heißt belegt: offline weiterarbeiten.

## Öffentliche Fassung

- Öffentlicher Spiegel auf GitHub (`maluramichael/re-nfsu`, Remote `github`), Freigabe der Autor 30.11.2026: bereinigte eigene History, je Veröffentlichung ein Snapshot-Commit über `pwsh -File tools/publish-public.ps1` (erst `-DryRun`, zeigt die Dateiliste). Nie direkt nach `github` pushen. eigener Server behält die volle History.
- Draußen bleiben nur die Pfade aus `tools/public/exclude.txt`: `CLAUDE.md`, `.claude/`, `tools/public/deny.txt`. Alles andere ist öffentlich und muss frei von privaten Angaben sein: keine IPs, Rechnernamen (XP-Testrechner, eigener Server, Build-Rechner), Pfade unter `C:/Users` oder `D:/development`, xp-gamefixes- und Abbildpfade (`dump/1`, `image.bin`), Kartennummern, Bilderordner, Lock-Namen, Kanboard. In Skripten über `.local/machine.json`, in Dokus allgemein: "XP-Testrechner", "Entwicklungsrechner", "Speicherabbild der eigenen Installation", "Caliko06-Klon (Commit `78f6fc3`)", Bilder nur mit Dateinamen.
- `tools/public/deny.txt` hält die Veröffentlichung an, sobald ein Muster im öffentlichen Baum (Inhalt oder Dateiname) trifft. Neue private Namen dort nachtragen. "der Autor" ist nur in `LICENSE` erlaubt.
- README, LICENSE (MIT, Michael Malura) englisch; README ohne Claude, mit den zwei Badges unter dem Titel. `docs/` bleibt deutsch.
- Kein Code aus dem Caliko06-Klon übernehmen (nur Wissen, Herkunft nennen). Keine Spieldaten, Texturen, entschlüsselten `.efx` und nichts zur SafeDisc-Entfernung einchecken. Bildschirmfotos des eigenen Nachbaus gehören nach `docs/screenshots/` (JPEG, in der README verlinkt) und halten die GitHub-Fassung aktuell (der Autor, 02.12.2026). Ganze Tabellen aus der Exe (mehr als etwa 16 Werte) sind ein offener Punkt der Inhaltsprüfung vom 30.11.2026; neue nicht ohne Rückfrage hinzufügen.
