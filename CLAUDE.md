# re-nfsu

Kompletter Reverse von Need for Speed Underground (PC, `Speed.exe` 1.4, md5 `95a0cba2466306469a33171e34995d05`, SafeDisc 2). Ziel: Funktionen benennen und dokumentieren, langfristig so weit, dass man das Spiel nachbauen oder tiefgreifend reparieren kann. Tickets: Kanboard-Board "RE NFSU".

## Regeln

- Privates Repo auf vault (`git@vault:maluramichael/re-nfsu.git`), Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`), pushen nach vault ist Auslieferung.
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projektordner (`*.gpr`, `*.rep`), Zugangsdaten. `.gitignore` deckt das ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren. Belegt und vermutet immer trennen; nur Belegtes kommt in `symbols.txt`.
- Andere Repos nur lesen (xp-gamefixes, Abbilder unter `D:/development/projects/games/xp-gamefixes/.local/nfsu/dump/`). Dort arbeiten andere Sessions.
- Ergebnisse je Subsystem als Markdown in `docs/` (Deutsch, echte Umlaute, keine Em-Dashes), jede Aussage mit Adresse und Beleg.
- Python nur über `uv run --no-project python -I`.
- Fallen auf beast: Bash läuft über einen rtk-Hook, der Backslashes in Heredocs auswertet (`\b` wird Steuerzeichen). Windows-Pfade mit Vorwärtsschrägstrichen schreiben oder Dateien mit dem Write-Werkzeug anlegen.

## Pfade

| | |
|---|---|
| Abbilder (Eingabe) | `D:/development/projects/games/xp-gamefixes/.local/nfsu/dump/1` und `/2`: `image.bin` (Datei-Offset = RVA, Basis `0x400000`), `sections.txt`, `modules.txt` |
| Ghidra | 12.1.4 unter `C:/tools/ghidra_12.1.4_PUBLIC`, headless über `support/analyzeHeadless.bat` |
| Ghidra-Projekt | `.local/ghidra/NFSU.gpr`, Programm `Speed14` (gitignored, wird von `ghidra/build.ps1` erzeugt) |
| Skripte | `ghidra/` (Java-GhidraScripts und `build.ps1`), `tools/` (Python) |
| Symbole | `symbols.txt` (belegt), `symbols_gc.txt` (abgeleitet per Reihenfolge aus der GameCube-Fassung, `tools/align_gc.py`), `imports.txt` (erzeugt von `tools/imports.py`), `callsites.txt` (aufgelöste Importaufrufe, `tools/resolve_stubs.py`) |
| Notizen | `docs/` |
| System-DLLs von usagi | `.local/usagi-dlls/` (für `tools/imports.py`, per `tools\usagi.ps1 get` aus xp-gamefixes geholt) |

## Projekt neu bauen

```
pwsh -File ghidra\build.ps1
```

Kopiert `image.bin` als `.local/ghidra/input/Speed14.bin`, importiert es mit `BinaryLoader` an `0x400000` (`x86:LE:32:default`, Compiler-Spec `windows`), dann:

1. `SetupNfsuImage.java` (preScript): teilt den Block laut `sections.txt` in `header`, `.text`, `.rdata`, `.data`, `stxt774`, `stxt371` mit Rechten aus den Characteristics, setzt `safedisc_entry` (Einstieg laut PE-Kopf) und legt den echten Einstieg `entry` an: Nach dem Entpacken steht am SafeDisc-Einstieg `0x79805e` ein `jmp 0x670cb5`.
2. `ImportSymbols.java imports.txt symbols.txt` (preScript, damit die Analyse die Namen schon kennt), danach Auto-Analyse.
3. `ImportSymbols.java` noch einmal als postScript: setzt die Namen erneut und prüft jedes Symbol. Letzte Zeile im Skript-Log `.local/ghidra/build-scripts.log`: `ImportSymbols: N Symbole (...), 0 Fehler`.

Ein vorhandenes Programm wird ersetzt (`-overwrite`). Dauer auf beast: siehe `docs/start.md`.

Ghidra 12 lehnt Projektpfade ab, in denen ein Ordner mit `.` beginnt (`Path element starting with '.' is not permitted`). Das Projekt liegt trotzdem in `.local/ghidra`; `build.ps1` legt die Junction `ghidra-db` (gitignored) darauf an und gibt Ghidra diesen Pfad. Für eigene headless-Aufrufe ebenfalls `ghidra-db` benutzen.

Abfragen ohne Änderung am Projekt:

```
C:/tools/ghidra_12.1.4_PUBLIC/support/analyzeHeadless.bat D:/development/projects/re/re-nfsu/ghidra-db NFSU -process Speed14 -noanalysis -readOnly -scriptPath D:/development/projects/re/re-nfsu/ghidra -postScript Inspect.java <ausgabeordner> 0x408830 0x4110d0
```

## Symbolformat (Befund 28.11.2026)

- `symbols.txt` und `imports.txt`: eine Zeile pro Symbol, `Name 0xADRESSE f|l` (f = Funktion, l = Stelle/Variable), `#` leitet Kommentarzeilen ein.
- Ghidra 12.1.4 bringt kein `ImportSymbolsScript.py` mehr mit (Jython ist entfernt, PyGhidra liefert nur `PyGhidraBasics.py`). Geprüft per Suche im Installationsordner. Deshalb liest `ghidra/ImportSymbols.java` genau dieses Format: `f` legt die Funktion an (disassembliert bei Bedarf) oder benennt sie um, `l` setzt ein primäres Label. Danach prüft es jedes Symbol und meldet Abweichungen als `FEHLER`.

## Importe (SafeDisc 2)

- Das Importverzeichnis im PE-Kopf gehört SafeDisc (eine Funktion je DLL). Die echte IAT liegt am Anfang von `.rdata` (`0x697000` bis `0x697430`), die originalen Import-Deskriptoren ab `0x6d1e24`.
- DLL-Namen und IAT-Bereiche sind lesbar. Für DDRAW, DINPUT, DINPUT8, DSOUND, NETAPI32, SHFOLDER, TAPI32, WINMM, WS2_32 und d3d9 ist die Namenstabelle erhalten; bei KERNEL32, USER32, GDI32, ADVAPI32 und SHELL32 fehlt sie (OriginalFirstThunk = 0).
- Die meisten Einträge zeigen auf SafeDisc-Stubs im Heap (`0x0154xxxx`, `0x016xxxxx`, nicht im Abbild). Direkt in eine DLL zeigende Einträge benennt `tools/imports.py` über die Exporte der DLLs von usagi (die XP-DLLs in xp-gamefixes `.local/xpdlls` sind für kernel32/advapi32 ein anderer Build und passen nicht).
- Stand: 48 Einträge per Namenstabelle, 14 per Export, 192 offen (`imp_<DLL>_<Index>`). Offene Einträge werden erst per Aufrufmuster benannt und dann in `symbols.txt` (mit Beleg in `docs/`), nicht in `imports.txt`.

Neu erzeugen:

```
uv run --no-project python -I tools/imports.py <dump>/image.bin <dump>/modules.txt .local/usagi-dlls D:/development/projects/games/xp-gamefixes/.local/xpdlls > imports.txt
```

Abbild 1 und 2 liefern dieselbe Datei.
