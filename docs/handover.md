# Übergabe

Stand 30.11.2026 abends. Für die nächste Session: zuerst `CLAUDE.md` und `docs/xp-build.md` lesen.

## Was steht (master)

- Eigene Engine in C++17 für Windows XP (CMake, VS 2022, v141_xp), läuft auf dem Entwicklungsrechner und ist XP-tauglich (Importe nur d3d9, DSOUND, KERNEL32, USER32, Subsystem 5.01).
- `nfsu.exe` mit den Modi `menu`, `race`, `track`, `car`. Fahrphysik als Nachbau des PhysicsMover 0x4774a0, Autos nach car.efx, Welt nach world*.efx mit nasser Straße und Spiegelung, Kamera 0x48bcb0, Unschärfe, Partikel, Original-HUD. Moduldokus: `docs/module-*.md`.
- Tests: `pwsh -File tools/build.ps1` (140 Fälle grün), Validierung `tools/validate.ps1`, Bilder per `-shot`.
- Rechnerangaben stehen in `.local/machine.json` (Vorlage `tools/machine.example.json`), XP-Lauf über `tools/run-xp.ps1`.

## Offen, in dieser Reihenfolge

1. **Zweig `wip/shader-neu` fertigstellen** (auf eigener Server): Shader eigenständig neu formulieren (des Autors Entscheidung für die öffentliche Fassung), gleiche Rechnung und Register. Abgebrochen bei car.vs/car.ps. Danach: bauen, Tests, Bildvergleich vorher/nachher (race 1001 Start, race 1102 `-autodrive` bei 17 s, `-mode car -car SKYLINE`, `-mode track`), Überschneidung mit den `fx/*.efx` je Datei deutlich unter 10 Prozent (6-Token-Folgen). Erst dann nach master mergen.
2. **`engine/assets/jdlz.cpp` eigenständig neu schreiben** (ist zu nah an Caliko06 `tools/census/jdlz.py`).
3. **Kleinigkeiten vor der Veröffentlichung:** Herkunft in `tests/test_car_render.cpp` (Cubemap-Seitenwahl), keine eigener Server-Commit-Hashes in `docs/xp-build.md`, kein Verweis auf `.local/tools/dis.py` in `docs/module-car_render.md`, `world_effects.cpp` auf die Flare-Tabelle verweisen statt sie doppelt zu führen.
4. **Veröffentlichen** (der Autor hat freigegeben): `pwsh -File tools/publish-public.ps1 -DryRun` (0 Treffer der Sperrliste), dann Repo `maluramichael/re-nfsu` auf GitHub anlegen (öffentlich), Snapshot pushen, `gh repo edit` mit Beschreibung (ein englischer Satz), Homepage, 5 bis 10 Topics. Vorher die vier Prüfpunkte erneut bestätigen und an der Karte festhalten: kein Code aus Caliko06, keine Spieldaten oder Exe-Teile außer den bewusst behaltenen Zahlentabellen (der Autor: behalten, jede mit Originaladresse), nichts zur SafeDisc-Entfernung, keine Geheimnisse oder privaten Pfade.
5. **Abnahme auf dem XP-Testrechner** mit dem Stand von Runde 2 (lief dort noch nicht).
6. **Spiel:** Wandreaktion des Originals, Drift-/Dragmodus, Nitro, Startimpuls 0x479640, heller Kasten der Minimap, Autopilot fährt langsam und teils falsch herum, Garage-Hintergrund in `-mode car`, Bildzeit (Cubemap zeichnet die Stadt sechsmal).

## Entscheidungen von der Autor (30.11.2026)

- Eigenständiges Spiel, keine Hooks, keine Original-DLLs, alter SafeDisc-/Ghidra-Weg entfernt.
- Exakt wie das Original nachbauen, Quelle ist das Dekompilat von Caliko06, in eigener Weise.
- Öffentlich auf GitHub mit frischer, bereinigter History; eigener Server behält alles. Lizenz MIT, Herkunftshinweis auf Caliko06. Shader eigenständig neu, Exe-Zahlentabellen behalten.
