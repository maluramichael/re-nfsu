# Übergabe

Stand 28.11.2026, 23 Uhr. Für jede Session, die hier weiterarbeitet. Details stehen in den verlinkten Dokumenten.

## Ziel

1. **Vollständiges Ghidra-Projekt** von `Speed.exe` 1.4: alle Funktionen erkannt, benannt, typisiert (Karte #3128).
2. **Eigener Code:** Funktionen der Engine Schritt für Schritt durch eigenen C++-Code ersetzen. Das läuft über die Hook-DLL `re.asi` im laufenden Originalspiel, jede Ersetzung wird im Prozess gegen das Original geprüft (Weg nach `docs/entscheidung-exe.md`).

Grenze (mit Michael besprochen): Es wird kein Programm gebaut, das das Spiel ohne seinen Kopierschutz startet. Die Hook-DLL läuft immer auf dem unveränderten Original mit SafeDisc. Die Analyse-Exe aus #3088 wird nicht weiterentwickelt, die Karte bleibt mit Tag `michael` gestoppt.

## Wie weit wir sind

| Bereich | Stand | Doku |
|---|---|---|
| Ghidra-Projekt | `pwsh -File ghidra\build.ps1`, rund 3 min, reproduzierbar aus dem RAM-Abbild. 12.030 Funktionen erkannt (9.041 aus der Auto-Analyse, Rest über Daten- und Codezeiger gesät) | `CLAUDE.md`, `docs/start.md` |
| Namen | 945 belegte Symbole, 0 Fehler: 534 Funktionen, 411 Stellen. Davon 192 Funktionen in `symbols.txt`, 19 per GameCube-Reihenfolge (`symbols_gc.txt`), 327 virtuelle Methoden (`symbols_vmethods.txt`, `Klasse::vmethod_N`) | `symbols*.txt` |
| Importe | 254 Importe rekonstruiert, 1.075 Aufrufstellen trotz SafeDisc-Weiche aufgelöst, 250 APIs mit Win32-Signaturen | `docs/safedisc.md`, `imports.txt`, `callsites.txt` |
| Subsysteme | Spielablauf (GameFlow), Speicher-Pools, Dateisystem/ResourceFile, 89 Konstruktoren, 49 Bildschirm-Fabriken, 71 vtables | `docs/gameflow.md`, `docs/dateisystem.md` |
| Hook-DLL | `re.asi` ersetzt 8 Funktionen, den ganzen String-Block `0x567ca0` bis `0x567e1a`: `bStringHash`, `bStrLen`, `bStrCpy`, `bStrNCpy`, `bStrCmp`, `bStrNCmp`, `bStrICmp`, `bStrCat`. Alle Selbsttests ok, Spiel läuft bis zum Titelbildschirm (usagi, 28.11.2026 22:49) | `docs/hook-dll.md` |

Grob eingeordnet: Erkannt ist fast alles, benannt sind erst rund 4 % der Funktionen (534 von 12.030), typisiert ist noch nichts. Eigener Code ersetzt 8 Funktionen. Beides ist der Anfang, nicht die Mitte.

## Was noch zu tun ist

In dieser Reihenfolge:

1. **Hook-DLL erweitern** (je Funktion etwa 15 bis 30 min): `bToUpper`, dann Mathe-Hilfen, dann Speicher-Pools (`newSlotPool`, `bMalloc`/`bFree`), Dateisystem (`CreateResourceFile`, `ResourceFile::BeginLoading`), Spielablauf (`GameFlow*`). Muster in `runtime/re/hooks.cpp`: erwartete Bytes, naked-Hülle mit der Registerübergabe des Originals (Disassembly vorher lesen), Selbsttest gegen das Original. Bauen mit `pwsh -File runtime\build.ps1`, prüfen mit `pwsh -File runtime\run-re.ps1`.
2. **#3128 Benennen:** `ExportFunctions.java` neu laufen lassen und `tools/align_gc.py` auf der größeren Funktionsliste wiederholen. Nach dem Säen passt die Anzahl zwischen den Ankern nicht mehr, deshalb liefert der Abgleich gerade 0 neue Namen; der Abgleich muss Lücken mit ungleicher Länge vertragen. Danach geerbte vmethods auf die Basisklasse umhängen.
3. **Strukturen typisieren:** `ResourceFile`, GameFlowManager, SlotPool als Ghidra-Datentypen, damit das Dekompilat lesbar wird.
4. **Soundbänke:** Die `.abk`-Dateien enthalten eigene x86-Routinen (laut nfsu1-recompiled 23 Blöcke). Für ein vollständiges Projekt mit erfassen.
5. **Größere Subsysteme ersetzen:** erst, wenn ihre Strukturen typisiert sind (Schritt 3).

## Werkzeuge

- Ghidra-Skripte in `ghidra/`: `SetupNfsuImage`, `ApplyCallSites`, `ImportSymbols`, `SeedFunctions`, `Inspect` (Aufrufer und Dekompilat), `ExportFunctions`, `HarvestErrorStrings`, `FindTraps`.
- Python in `tools/` (immer `uv run --no-project python -I`): `imports.py`, `resolve_stubs.py`, `harvest_gameflow.py`, `harvest_slotpools.py`, `harvest_classes.py`, `harvest_vtables.py`, `harvest_vmethods.py`, `align_gc.py`, Tests `test_*.py`.
- Laufzeit in `runtime/` (v141_xp, `pwsh -File runtime\build.ps1`): `re` (Hook-DLL), `crashlog` (Ausnahmen protokollieren), `memdump`.
- usagi nur mit Lock: `uv run --no-project D:/development/projects/homelab/xpctl/client/xpctl.py --host 192.168.2.20 lock private-re-nfsu --minutes 15`, danach `unlock`. `run-re.ps1` holt und gibt das Lock selbst.

## Fallen

- Bash auf beast: Der rtk-Hook wertet Backslash-Folgen in Heredocs und Strings aus (`\0` wird NUL, `\r` wird CR). Dateien mit Windows-Pfaden oder Escapes über das Write-Werkzeug anlegen.
- Selbst gesetzte usagi-Locks laufen ab; vor jedem Befehl auf usagi das Lock halten.
- Stürzt schon das Original ohne Hook-DLL in der D3D-Initialisierung ab (Screenshot "BitBlt fehlgeschlagen"), liegt es an usagi. Abhilfe: unter Lock `xpctl.py ... run shutdown -r -f -t 5` (`-f` nötig bei gesperrtem Desktop), warten, bis xpctl wieder antwortet.
- SafeDisc beendet das Spiel, wenn System-DLLs gepatcht werden. Hooks nur in `.text` von `Speed.exe`, und erst, wenn die erwarteten entschlüsselten Bytes dastehen.
