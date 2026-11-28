# re-nfsu

Kompletter Reverse von Need for Speed Underground (PC, `Speed.exe` 1.4, md5 `95a0cba2466306469a33171e34995d05`, SafeDisc 2). Ziel: die Exe nach und nach verstehen, Funktionen benennen und dokumentieren, langfristig so weit, dass man das Spiel nachbauen oder tiefgreifend reparieren kann.

Privat (vault), weil hier Analysen der Exe liegen. Keine Spieldateien, keine Exe und keine Speicherabbilder einchecken.

## Ausgangslage

- Fix-Pack [xp-gamefixes](https://github.com/maluramichael/xp-gamefixes): `games/nfsu/README.md` erklärt jede bisher gepatchte Stelle, `games/nfsu/symbols.txt` hat alle belegten Adressen (`Name 0xADRESSE f|l`).
- Speicherabbilder nach dem Entpacken (SafeDisc): auf beast unter `D:\development\projects\games\xp-gamefixes\.local\nfsu\dump\1` und `\2` (`image.bin`, Datei-Offset = RVA, Basis `0x400000`), gezogen mit `tools/dumper` aus xp-gamefixes.
- Werkzeuge: `tools/analysis/retool.py` in xp-gamefixes, Ghidra headless `C:\tools\ghidra_12.1.4_PUBLIC`.
- Quellen: Decompilation `nfsug` (GameCube, mit Symbolen) von dbalatoni13, NFSU-XtendedInput, NFSUExOpts (Adressen für die PC-Exe). Fremden Code nur lesen.

## Aufbau (geplant)

- `ghidra/`: Projekt-Export bzw. Skripte, die das Projekt aus dem Abbild neu aufbauen.
- `symbols.txt`: gemeinsame Symbolliste (wächst aus xp-gamefixes und eigener Analyse).
- `docs/`: Notizen je Subsystem (Renderer, Frontend, Eingabe, Physik, Dateiformate).

Tickets: Kanboard-Board "RE NFSU".
