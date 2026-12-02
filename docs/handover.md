# Übergabe

Stand 02.12.2026. Für die nächste Session: zuerst `CLAUDE.md` und `docs/xp-build.md` lesen.

## Was steht (master)

- Eigene Engine in C++17 für Windows XP (CMake, VS 2022, v141_xp), läuft auf dem Entwicklungsrechner und ist XP-tauglich (Importe nur d3d9, DSOUND, KERNEL32, USER32, Subsystem 5.01).
- `nfsu.exe` mit den Modi `menu`, `race`, `track`, `car`. Fahrphysik als Nachbau des PhysicsMover 0x4774a0, Autos nach car.efx, Welt nach world*.efx mit nasser Straße und Spiegelung, Kamera 0x48bcb0, Unschärfe, Partikel, Original-HUD. Moduldokus: `docs/module-*.md`.
- Tests: `pwsh -File tools/build.ps1` (140 Fälle grün), Validierung `tools/validate.ps1`, Bilder per `-shot`.
- Rechnerangaben stehen in `.local/machine.json` (Vorlage `tools/machine.example.json`), XP-Lauf über `tools/run-xp.ps1`.

## Erledigt am 02.12.2026

- Shader eigenständig neu (Merge `wip/shader-neu`): mit `-fixed-dt` pixelgleich zu vorher, 6-Token-Überschneidung mit `fx/*.efx` höchstens 2,6 Prozent je Datei.
- `engine/assets/jdlz.cpp` eigenständig neu, Test `jdlz_stream`.
- Kleinigkeiten (Cubemap-Herkunft, keine eigener Server-Hashes, kein `dis.py`-Verweis, Flare-Tabelle nur in `fx/lamp_flares`), Adressen an allen behaltenen Exe-Tabellen.
- Veröffentlicht: github.com/maluramichael/re-nfsu, ein Snapshot-Commit, 277 Dateien, Sperrliste 0 Treffer. `docs/handover.md` ist von der Veröffentlichung ausgeschlossen (`tools/public/exclude.txt`). Neue Stände nur über `pwsh -File tools/publish-public.ps1` (erst `-DryRun`).
- Leistungsklasse RideInfo+0x424 (0x57f2b0/0x581b30) und Startimpuls 0x479640 nachgebaut, HUD-Schaltlicht nutzt die Klasse. Die Lücke SKYLINE 0-60 mph (4,38 s) erklärt der Impuls nicht (Allrad löst ihn nicht aus).
- Minimap-Kasten untersucht: Rechnung entspricht world.efx, Textur ist deckend dunkelblau; ohne Vergleichsbild vom Original kein Fehler belegt (`module-hud.md`).

## Erledigt am 02.12.2026 nachmittags und abends (ohne XP-Testrechner)

- Wandstoß und Auto gegen Auto nach Contact::ResolveImpulse 0x46bae0, Crashkamera ab Stoß 35.
- Gummiband der KI (0x44bd10, Tabelle RacerAITuning 0x34b00), eigene Rücksetzregeln gegen Durchfallen und Festfahren.
- Tuning-Stufen (`-tune 0..3`, BuildCarPhysicsInfo 0x575960), Nitro für Spieler (Leertaste, N) und KI, N2O-Ring im HUD.
- Eine Flare-Logik (Stadt nutzt fx::build_flare), Bildzeit geklärt (32-Hz-VSync der Fernsitzung).
- Werkzeuge zum Lesen des Speicherabbilds liegen lokal in `.local/`: `peek.py` (Werte), `dis.py` (Disassemblierung, braucht capstone über `uv run --with capstone`), `xref.py` (Aufrufe und Zeiger auf eine Adresse). Nicht ins Repo, sie lesen `.local/memdump`.

## Erledigt am 02.12.2026 spät (Ziel: Karte komplett ohne XP-Abnahme)

- Drift- und Dragphysik nach Rennart (`-event`, aus dem Menü), Gegenlenktabelle der Straßenrennen korrigiert (b45fb83).

## Arbeitsliste bis "Karte fertig" (Reihenfolge, Zeitrahmen je Punkt)

1. Drift-Wertung und Rennregeln: DriftManager 0x43e310, Intensität 0x43e540, Bonus 0x43e6e0, Multiplikator 0x43e790, Tabelle 0x43eb00, vier Wertungssätze ohne echte Gegner, Drift-HUD (etwa 3 h).
2. Kleine Punkte: Escape pausiert, Ergebnisbild, HUD-Tabelle, Zittern im Stand, nfsu_validate auf car.efx und neue Welt (je 30 bis 60 min).
3. Drag: Getriebe von Hand (DragDriver), Startlinie, Spurwechsel 0x45cff0/0x45d970, Motorhitze Engine+0x8c, Drag-HUD; vorher prüfen, ob die 13xx-Strecken lokal da sind.
4. Garage: Tuning-Stufen im Menü wählen (FRONTA.BUN ist auch im Original leer, also kein fehlender Hintergrund; garage.md lesen).
5. Weitere Planpunkte aus `xp-build.md` "Offene Punkte" (Funken, Lichtstreifen, Vinyls, LightTree, Rückspiegel, DirectInput, Sound mit vier Stimmen).
6. GJK-Kontaktsuche (0x467700, 0x471de0) zuletzt, Wächter: race_sim_1001/1102 alle im Ziel, höchstens 8 Rücksetzungen.
7. Nach jedem großen Punkt GitHub-Stand über `tools/publish-public.ps1` (erst `-DryRun`).

Bleibt ein Punkt nach doppeltem Zeitrahmen hängen: Stand committen, Lücke in `xp-build.md`, Frage sammeln, weiter.

## Offen, in dieser Reihenfolge

1. **Abnahme auf dem XP-Testrechner** zurückgestellt: Der Rechner ist laut der Autor (02.12.2026) einige Wochen außer Betrieb, so lange ohne ihn weiterarbeiten. Danach: `pwsh -File tools/run-xp.ps1 -Seconds 45 "-ExtraArgs:-mode race -track 1001 -autodrive"`, dazu ein Vergleichsbild der Minimap im Original.
2. **Spiel:** Kontaktsuche über GJK statt der eigenen Kugeln (0x467700, 0x471de0), Nitro-Prüfungen der KI 0x44cb90/0x44cca0, Lücke SKYLINE 0-60 mph (4,38 s), Autopilot fährt langsam und lenkt in den Absperrkeil auf 1102, Garage zum Wählen der Tuning-Stufen. Bildzeit nur auf dem XP-Testrechner messen.
3. Eigene Rücksetzregeln in `RaceSimulation` (Stillstand, kein Fortschritt 15 s, freier Fall): Ursache des Durchfallens ist die rein waagrechte Kontaktsuche an Wänden; Autos können sich in Ecken festfahren und langsam einsinken (1102 bei 1490, 667).

## Entscheidungen von der Autor (30.11.2026)

- Eigenständiges Spiel, keine Hooks, keine Original-DLLs, alter SafeDisc-/Ghidra-Weg entfernt.
- Exakt wie das Original nachbauen, Quelle ist das Dekompilat von Caliko06, in eigener Weise.
- Öffentlich auf GitHub mit frischer, bereinigter History; eigener Server behält alles. Lizenz MIT, Herkunftshinweis auf Caliko06. Shader eigenständig neu, Exe-Zahlentabellen behalten.
