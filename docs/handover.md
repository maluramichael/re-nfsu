# Übergabe

Stand 07.12.2026. Für die nächste Session: zuerst `CLAUDE.md` und `docs/xp-build.md` lesen.

## Was steht (master)

- Eigene Engine in C++17 für Windows XP (CMake, VS 2022, v141_xp). Aufbau: `docs/architecture.md`. Moduldokus: `docs/module-*.md`.
- Spiel: Hauptmenü, Schnellrennen, Karriere "Go Underground" bis zum Finale, Rundkurs, Sprint, Drift, Drag, Lap Knock Out, Zeitfahrt, Filme. Launcher und Setup (englisch), Release über Tag `v*`.
- Bauen und testen: `pwsh -File tools/build.ps1`. Prüfen (Format, Lint, ASan, Leck): `pwsh -File tools/check.ps1`. Galerie: `tools/shots.ps1`, Fortschritt: `tools/progress.py`.
- Spielerprofile mit Namenseingabe (Karte 3534, `module-frontend.md`): vor dem Hauptmenü, Stand je Profil. Vergleich mit dem Original fehlt; Bilder mit `-profiles <testordner> -keys accept,type:Max -shot ...`.
- Schnell prüfen: `-turbo`, `-speed`, `-event-id <n>` (mit `-career <testdatei>`), `-autodrive`, `-overcar`, alle auch im Launcher unter Developer.
- Autopilot (Karte 3542, `docs/durchspielen.md`): `pwsh -File tools/autopilot.ps1` spielt die Karriere mit echten Eingaben, einzige Hilfe ist das Über-Auto. Stand und offene Events stehen dort.
- Rechnerangaben in `.local/machine.json`, XP-Lauf über `tools/run-xp.ps1`.

## Nacht 06./07.12.2026: selbst entschieden (der Autor schlief)

- Zeitfahrten (Karte 3474, Tag `michael`): Limits und Physik bleiben wie belegt. Leicht in sechs von sieben schaffbar, mittel und schwer rechnerisch nicht. Es fehlt eine Messung im Original; auf dem Entwicklungsrechner startet die SafeDisc-geschützte Exe nicht, Kopierschutz wird nicht umgangen.
- Keine neuen Exe-Tabellen über 16 Werten: Drag-Schaltfenster (36), Rufsterne (48), Beläge 0x6ef2f0 (87) sind Näherung oder offen.
- Verkehr (Karte 3457): wie das Original, sechs Modelle, keine Busse; vereinfacht auf der Spur, Fahrphysik erst nach einem Treffer.
- Zeitquelle: variabler Schritt (`core/frame_clock.h`) statt fester Ticks.
- Launcher und Setup sind englisch (Playbook Abschnitt 2).
- Die Projektseite auf malura.de ist veröffentlicht, Blogposts keine.

## Erledigt am 02.12.2026

- Shader eigenständig neu (Merge `wip/shader-neu`): mit `-fixed-dt` pixelgleich zu vorher, 6-Token-Überschneidung mit `fx/*.efx` höchstens 2,6 Prozent je Datei.
- `engine/assets/jdlz.cpp` eigenständig neu, Test `jdlz_stream`.
- Kleinigkeiten (Cubemap-Herkunft, keine eigener Server-Hashes, kein `dis.py`-Verweis, Flare-Tabelle nur in `fx/lamp_flares`), Adressen an allen behaltenen Exe-Tabellen.
- Veröffentlicht: github.com/maluramichael/re-nfsu mit der normalen History (seit 05.12.2026, Karte 3341), `git push` geht an eigener Server und GitHub.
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
2. Erledigt (06.12.2026): Drag-Rennen spielbar, Stand, Abweichungen und Offenes in `module-drag.md` (Querverkehr, Streckenlinie, Drag-Kameras fehlen).
3. Weitere Planpunkte aus `xp-build.md` "Offene Punkte" (Funken, Lichtstreifen, Vinyls, LightTree, Rückspiegel, Sound mit vier Stimmen, Optionsmenü, Rangliste im Straßenrennen).
4. GJK-Kontaktsuche (0x467700, 0x471de0) zuletzt, Wächter: race_sim_1001/1102 alle im Ziel, höchstens 8 Rücksetzungen.
5. Am Ende einer Karte pushen (`git push`, geht an eigener Server und GitHub).

Bleibt ein Punkt nach doppeltem Zeitrahmen hängen: Stand committen, Lücke in `xp-build.md`, Frage sammeln, weiter.

## Offen, in dieser Reihenfolge

1. **Abnahme auf dem XP-Testrechner** zurückgestellt: Der Rechner ist laut der Autor (02.12.2026) einige Wochen außer Betrieb, so lange ohne ihn weiterarbeiten. Danach: `pwsh -File tools/run-xp.ps1 -Seconds 45 "-ExtraArgs:-mode race -track 1001 -autodrive"`, dazu ein Vergleichsbild der Minimap im Original.
2. **Spiel:** Kontaktsuche über GJK statt der eigenen Kugeln (0x467700, 0x471de0), Nitro-Prüfungen der KI 0x44cb90/0x44cca0, Lücke SKYLINE 0-60 mph (jetzt 4,57 s, Kette laut Karte 3474 wie im Code, siehe `module-dynamics.md` "Offen"), Autopilot fährt langsam und lenkt in den Absperrkeil auf 1102. Bildzeit nur auf dem XP-Testrechner messen.
3. Eigene Rücksetzregeln in `RaceSimulation` (Stillstand, kein Fortschritt 15 s, freier Fall): Ursache des Durchfallens ist die rein waagrechte Kontaktsuche an Wänden; Autos können sich in Ecken festfahren und langsam einsinken (1102 bei 1490, 667).

## Entscheidungen von der Autor (30.11.2026)

- Eigenständiges Spiel, keine Hooks, keine Original-DLLs, alter SafeDisc-/Ghidra-Weg entfernt.
- Exakt wie das Original nachbauen, Quelle ist das Dekompilat von Caliko06, in eigener Weise.
- Öffentlich auf GitHub mit der normalen, am 05.12.2026 per filter-repo bereinigten History. Lizenz MIT, Herkunftshinweis auf Caliko06. Shader eigenständig neu, Exe-Zahlentabellen behalten.

## Fragen an der Autor (gesammelt 02.12.2026)

1. Lenkhilfskraft 0x42a860 und Motorwackeln 0x46ccc0: die erste hängt an Objekten car+0x30/+0x34 mit offener Bedeutung, die zweite hat keinen bekannten Verbraucher. Offen lassen oder tiefer graben?
2. Zittern im Stand (rund 0,03 m/s): die Ruhedämpfung ist wie im Original gebaut. Ohne Vergleich auf dem XP-Testrechner nicht als Fehler belegbar, bis XP-Testrechner zurück ist offen lassen?
3. Garage: Autowahl und Tuning sind eigene Bildschirme auf den Originalpaketen (Listen, Preise, Logos baut das Spiel im Code). Reicht das, oder soll die optische Garage (Karosserie, Felgen, Lack, Vinyls) mit in die Karte?
4. DirectInput: Belegung ist eigen (X lenkt, Y Gas/Bremse). Hast du ein Lenkrad oder Pad zum Testen, und welche Belegung erwartest du?
5. Drag: Die Schaltfenster je Leistungsklasse und Gang stehen in der Exe-Tabelle 0x6fff60 (4 x 9 = 36 Werte). Darf sie wie die anderen Fahrtabellen in den Code (Regel: über 16 Werte nur nach Rückfrage)? Bis dahin rechnet der Drag mit einer Näherung (`drag::shift_window`). Das Schaltlicht der Straßenrennen enthält die Tabelle schon (`engine/hud/hud_formulas.cpp`, `shift_light_margin`): behalten oder auch ersetzen?
