# Übergabe

Stand 28.11.2026 abends. Für jede Session, die hier weiterarbeitet. Details in den verlinkten Dokumenten.

## Ziel

1. **Vollständiges Ghidra-Projekt** von `Speed.exe` 1.4: alle Funktionen erkannt, benannt, typisiert (Karte #3128).
2. **Eigener Code:** Funktionen der Engine Schritt für Schritt durch eigenen C++-Code ersetzen, über die Hook-DLL `re.asi` im laufenden Originalspiel, jede Ersetzung gegen das Original geprüft (Weg nach `docs/entscheidung-exe.md`).

Grenze (mit Michael besprochen): Es wird kein Programm gebaut, das das Spiel ohne seinen Kopierschutz startet. Die Hook-DLL läuft immer auf dem unveränderten Original. Die Analyse-Exe aus #3088 wird nicht weiterentwickelt.

## Was steht

| Bereich | Stand | Doku |
|---|---|---|
| Ghidra-Projekt | `pwsh -File ghidra\build.ps1`, rund 3 min; 12.030 Funktionen, 618 belegte Symbole, 0 Fehler | `CLAUDE.md`, `docs/start.md` |
| Importe | 1075 Aufrufstellen aufgelöst, 250 APIs mit Win32-Signaturen in Ghidra | `docs/safedisc.md`, `callsites.txt` |
| Namen | Spielablauf, Speicher-Pools, Dateisystem, ResourceFile, 89 Konstruktoren, 49 Bildschirm-Fabriken, 70 vtables, String-Funktionen | `docs/gameflow.md`, `docs/dateisystem.md`, `symbols.txt`, `symbols_gc.txt` |
| Hook-DLL | `re.asi` ersetzt bStringHash, bStrLen, bStrCmp, bStrICmp; Spiel läuft bis zum Titelbildschirm | `docs/hook-dll.md` |
| Fahrplan | Etappen und Stand | `docs/fahrplan.md` |
| Quellen | nfsug (GameCube, CC0, lokal in `_extern`), NFSU-XtendedInput, nfsu1-recompiled (nur Inspiration) | `docs/quellen.md` |

## Werkzeuge

- Ghidra-Skripte in `ghidra/`: `SetupNfsuImage`, `ApplyCallSites`, `ImportSymbols`, `SeedFunctions`, `Inspect` (Aufrufer und Dekompilat), `ExportFunctions`, `HarvestErrorStrings`, `FindTraps`.
- Python in `tools/` (immer `uv run --no-project python -I`): `imports.py`, `resolve_stubs.py`, `harvest_gameflow.py`, `harvest_slotpools.py`, `harvest_classes.py`, `harvest_vtables.py`, `align_gc.py`, Tests `test_*.py`.
- Laufzeit in `runtime/` (v141_xp, `pwsh -File runtime\build.ps1`): `re` (Hook-DLL), `crashlog` (Ausnahmen protokollieren), `memdump`.
- usagi nur mit Lock: `uv run --no-project D:/development/projects/homelab/xpctl/client/xpctl.py --host 192.168.2.20 lock private-re-nfsu --minutes 15`, danach `unlock`. Lauf der Hook-DLL: `pwsh -File runtime\run-re.ps1`.

## Nächste Schritte

1. **#3128 Benennen:** `ExportFunctions.java` neu laufen lassen und `tools/align_gc.py` auf der größeren Funktionsliste wiederholen (mehr Funktionen = vollständigere Lücken zwischen Ankern). Methoden über die 213 Codezeiger-Tabellen benennen (vtable-Index gegen Konstruktoren). Danach Strukturen typisieren (`ResourceFile`, GameFlowManager, SlotPool).
2. **Hook-DLL erweitern:** übrige String-Funktionen (`bStrCpy`, `bStrNCpy`, `bStrNCmp`, `bStrCat`), dann Mathe-Hilfen, dann Speicher-Pools. Muster in `runtime/re/hooks.cpp`: erwartete Bytes, naked-Hülle mit der Registerübergabe des Originals, Selbsttest.
3. **Soundbänke:** Die `.abk`-Dateien enthalten eigene x86-Routinen (laut nfsu1-recompiled 23 Blöcke). Für ein vollständiges Projekt mit erfassen.

## Fallen

- Bash auf beast: der rtk-Hook wertet Backslash-Folgen in Heredocs und Strings aus. Dateien mit Windows-Pfaden oder Escapes über das Write-Werkzeug anlegen.
- Selbst gesetzte usagi-Locks laufen ab; vor jedem Befehl auf usagi das Lock halten.
