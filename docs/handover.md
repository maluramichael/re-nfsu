# Übergabe

Stand 02.12.2026. Für die nächste Session: zuerst `CLAUDE.md` und `docs/xp-build.md` lesen.

## Was steht (master)

- Eigene Engine in C++17 für Windows XP (CMake, VS 2022, v141_xp), läuft auf dem Entwicklungsrechner und ist XP-tauglich (Importe nur d3d9, DSOUND, DINPUT8, KERNEL32, USER32, Subsystem 5.01).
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
- Pausemenü (MU_Pause_PC.fng) und Ergebnis (PostRaceResults.fng), Ziellinie auf Sprints, nfsu_validate mit car.efx und world.efx.
- Drift-Wertung (DriftManager 0x43e310) mit Rangliste, HUD_Drift.fng, Belag 3 als Bonus (`module-drift.md`).
- Belag je Rad mit Reibwerten 0x6ef2f0; Autowahl mit 3D-Auto und Tuning der neun Leistungspfade im Menü.
- Track-Modus mit Spielprojektion 0x40dd00, Teststrecke 1099 lädt, DirectInput 8 für Lenkrad und Pad.
- README mit Bildern (`docs/screenshots/`, Freigabe der Autor 02.12.2026), GitHub-Fassung nach jedem großen Punkt erneuert.
- Geprüft: Die Straßenphysik ist seit 30.11. unverändert (A/B-Messung an drei Ständen). Das "zu schnelle" Auto, das der Autor sah, war ein Testlauf mit `-fixed-dt 0.05` und Autopilot.

## Arbeitsliste bis "Karte fertig" (Reihenfolge, Zeitrahmen je Punkt)

1. Erledigt: Drift-Wertung, Pause, Ergebnis, nfsu_validate, Garage (Autowahl und Tuning), Belag, DirectInput.
2. **Drag als Nächstes.** Strecken 1201, 1202, 1206, 1207, 1210, 1214 (Region L1RB/L1RC) liegen lokal vor. Die Spezifikation liegt halb fertig in `.local/drag_spec.md` (nicht im Repo, Agent beim Soft-Shutdown angehalten): Abschnitte 2.2 bis 4 (Handschaltung, Startlinie, Schaltbewertung 0x46e940, Motorhitze Engine+0x8c, Getriebe) sind ausgearbeitet, Rennaufbau, Spurwechsel 0x45cff0/0x45d970/0x44a1e0, KI, HUD (HudTachDrag 0x4a3f00, drag_HUD_test.fng) und Kameras fehlen. Rennaufbau, Drag-HUD, Schaltbewertung und Ergebnis stehen in `.local/drag_spec_teil_b.md` (ebenfalls lokal). Vorgehen wie beim Drift: Spezifikation zusammenführen, dann `engine/game/drag_*`, Test, Bild, `docs/module-drag.md`.
3. Weitere Planpunkte aus `xp-build.md` "Offene Punkte" (Funken, Lichtstreifen, Vinyls, LightTree, Rückspiegel, Sound mit vier Stimmen, Optionsmenü, Rangliste im Straßenrennen).
4. GJK-Kontaktsuche (0x467700, 0x471de0) zuletzt, Wächter: race_sim_1001/1102 alle im Ziel, höchstens 8 Rücksetzungen.
5. Nach jedem großen Punkt GitHub-Stand über `tools/publish-public.ps1` (erst `-DryRun`).

Bleibt ein Punkt nach doppeltem Zeitrahmen hängen: Stand committen, Lücke in `xp-build.md`, Frage sammeln, weiter.

## Offen, in dieser Reihenfolge

1. **Abnahme auf dem XP-Testrechner** zurückgestellt: Der Rechner ist laut der Autor (02.12.2026) einige Wochen außer Betrieb, so lange ohne ihn weiterarbeiten. Danach: `pwsh -File tools/run-xp.ps1 -Seconds 45 "-ExtraArgs:-mode race -track 1001 -autodrive"`, dazu ein Vergleichsbild der Minimap im Original.
2. **Spiel:** Kontaktsuche über GJK statt der eigenen Kugeln (0x467700, 0x471de0), Nitro-Prüfungen der KI 0x44cb90/0x44cca0, Lücke SKYLINE 0-60 mph (4,38 s), Autopilot fährt langsam und lenkt in den Absperrkeil auf 1102. Bildzeit nur auf dem XP-Testrechner messen.
3. Eigene Rücksetzregeln in `RaceSimulation` (Stillstand, kein Fortschritt 15 s, freier Fall): Ursache des Durchfallens ist die rein waagrechte Kontaktsuche an Wänden; Autos können sich in Ecken festfahren und langsam einsinken (1102 bei 1490, 667).

## Entscheidungen von der Autor (30.11.2026)

- Eigenständiges Spiel, keine Hooks, keine Original-DLLs, alter SafeDisc-/Ghidra-Weg entfernt.
- Exakt wie das Original nachbauen, Quelle ist das Dekompilat von Caliko06, in eigener Weise.
- Öffentlich auf GitHub mit frischer, bereinigter History; eigener Server behält alles. Lizenz MIT, Herkunftshinweis auf Caliko06. Shader eigenständig neu, Exe-Zahlentabellen behalten.

## Fragen an der Autor (gesammelt 02.12.2026)

1. Lenkhilfskraft 0x42a860 und Motorwackeln 0x46ccc0: die erste hängt an Objekten car+0x30/+0x34 mit offener Bedeutung, die zweite hat keinen bekannten Verbraucher. Offen lassen oder tiefer graben?
2. Zittern im Stand (rund 0,03 m/s): die Ruhedämpfung ist wie im Original gebaut. Ohne Vergleich auf dem XP-Testrechner nicht als Fehler belegbar, bis XP-Testrechner zurück ist offen lassen?
3. Garage: Autowahl und Tuning sind eigene Bildschirme auf den Originalpaketen (Listen, Preise, Logos baut das Spiel im Code). Reicht das, oder soll die optische Garage (Karosserie, Felgen, Lack, Vinyls) mit in die Karte?
4. DirectInput: Belegung ist eigen (X lenkt, Y Gas/Bremse). Hast du ein Lenkrad oder Pad zum Testen, und welche Belegung erwartest du?
5. Drag: Die Schaltfenster je Leistungsklasse und Gang stehen in der Exe-Tabelle 0x6fff60 (4 x 9 = 36 Werte). Darf sie wie die anderen Fahrtabellen in den Code (Regel: über 16 Werte nur nach Rückfrage)?
