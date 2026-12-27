# Karriere: Schichten, Regeln, Spielstand

## Karriere (Meilensteine 1 und 2, Karte 3367)

GO UNDERGROUND im Hauptmenü führt in die Karriere. Regeln nach dem Original, am Dekompilat des Caliko06-Klons (Commit `78f6fc3`) und am eigenen Speicherabbild gelesen. Prüfstein für die Freischaltfolge ist dessen Orakel `census/career_oracle.json` (eine Karriere, immer das kleinste offene Event gewonnen).

### Schichten

| Teil | Dateien | Inhalt |
|---|---|---|
| Daten | `assets/track_data` (Events 0x34a02, Preise 0x34a01), `assets/car_presets` (0x30220) | nur Lesen |
| Karriere | `game/career` | Status je Event, Freischaltung, Geld, Leistungsteile, Sperren, Safety Races, Spielstand |
| Laufendes Event | `game/career_run` | Etappen, Ergebniszeilen, Punkte, Gesamtwertung, Sieg, Knöpfe nach dem Rennen |
| Rennbrücke | `game/career_race` | `RaceSetup` aus dem Event, Ergebniszeilen aus der Simulation |
| Bildschirme | `frontend/career_screens`, `career_shop`, `post_race_screens`, `race_results` | Originalpakete füllen, Seiten nach dem Rennen |
| App | `app/menu_mode`, `app/post_race`, `app/career_store` | Moduswechsel, Tasten, Datei |

### Daten und Regeln

- **Events:** 116 Sätze zu 0x14c Byte (Caliko06 `race_setup.md`, `rivals.md` 1.1). Die ids sind nicht lückenlos (0..113 ohne 85, dazu 120..122); alles läuft über die id.
- **Öffnen** (ArePrerequisitesDone 0x5a0fc0, OpenAvailableEvents 0x5a1100, RefreshOpenEvents 0x5a2270): beim Aufbau der Karte, aufsteigend nach id mit sofort geschriebenem Status, höchstens 12 Events. Junkman- und Samantha-Events zählen laut Prüfung auch verloren (Status 4 oder 5) als erledigt. Der Durchgang öffnet ein verlorenes Event aber zuerst wieder (0x5a12b7..0x5a1332), und die Prüfung liest dieses Statusbyte direkt (0x5a17d0). Für einen Nachfolger mit höherer id greift die Regel deshalb nie, solange niemand Status 4 schreibt (kein Schreiber gefunden): auch die sieben Zeitfahrten (7, 15, 26, 47, 68, 77, 97) muss man gewinnen.
- **Turniere** (kind 1): alle Etappen mit denselben Gegnern. Punkte je Platz 8, 6, 4, 2 (0x6ee3c4, Leser 0x5a29c0). Gesamtwertung stabil sortiert (0x5a2ab0), bei Gleichstand steht der Spieler vorn, weil er zuerst angemeldet ist. Sieg (DidPlayerWin 0x5a2f10): jede Etappe beendet und vorn in den Punkten. Gespeichert und verbucht wird erst beim Verlassen; mitten im Turnier aufzugeben verliert das Event.
- **Andere Events:** in jeder Etappe Erster. Time-Trial: Zeit echt kleiner als `+0x1c[Schwierigkeit]`; die Einheit ist Sekunden (0x4b5fe9 rechnet mit 4000 Ticks je Sekunde um).
- **Gegner:** der Preset-Hash der Gegnerzeile wählt eine Zeile aus 0x30220 (alle 313 Zeilen treffen, 20 Automodelle). Das Auto trägt Lack und Anbauteile des Presets, bekommt das Können `skill[Schwierigkeit]`, Gummiband S (`+0x12c`) und beim Driften den Punktefaktor `+0x13c`. Die Leistungsstufen übernimmt es vom Spieler.
- **Geld:** neue Karriere = Preisgeld von Event 0 (10000) minus Startauto (MIATA, CarTypeInfo `+0xc7c` = 9500). Nur der Sieg zahlt.
- **Leistungsteile:** neun Pfade, drei Stufen, jede Stufe einzeln. Kategorie je Pfad 0x5a0350, Preis aus 0x34a01, frei erst nach dem Event, das die Stufe als Belohnung nennt (0x5a1550). Turniere verlangen alle freien Stufen (0x5a1fa0, Meldung 0xc00999e5).
- **Safety Races** (120..122): sind nur Turniere offen und die fehlenden Teile teurer als das Bargeld (0x5a2040), öffnet die Karte eines davon (0x5a1850), mit Preisgeld nach Fortschritt (0x5a1b10: 225/300/375, 525/700/825, 2250/3000/3750). Solange es offen ist, sind die anderen Events gesperrt (Meldung 0x9837c6f6; der Schreiber des Merkers hinter 0x4c5f80 ist nicht gelesen, vermutet).
- **Autos und Strecken:** im Schnellrennen gesperrt, bis das belohnende Event gewonnen ist (0x5a1630, 0x5a16f0). Autos mit CarTypeInfo +0xc58 == 0 sind immer frei (0x4bc170). Mit geladenem Spielerprofil gelten die Sperren von Anfang an, ohne Profil (Testschalter) erst mit begonnener Karriere (`frontend/spielerprofile.md`).

### Bildschirme

- `MU_UG_UndergroundMenu.fng`: Bargeld, RACE MAP, CUSTOMIZE, SAVE. RANKINGS öffnet die Rangliste, STATISTICS die Statistik, MAGAZINES die Magazinliste (`frontend/karriere-bildschirme.md`). Nach dem Finale sind auch RACE MAP, SAVE und CUSTOMIZE gesperrt, mit der Meldung 0xb0e803e8.
- `MU_UG_MapScreen.fng`: offene Events mit Rennart, Titel, Runden, Prozent fertig. Der Cursor steht auf einem offenen Safety Race.
- `MU_UG_EventBriefing.fng`: Beschreibung (bei Time-Trial mit Zeitlimit), drei Preisgelder, Auftraggeber mit Porträt (`+0x130` ist der Texturhash `HEAD_*`).
- CUSTOMIZE führt in die Garage (`module-garage.md`). Unter "Performance" liegt eine eigene Darstellung auf `MU_PerformanceStats.fng` (hoch/runter Pfad, links/rechts Stufe, Enter kauft oder baut ein). Das Original führt über Marke und Rückfrage.
- Nach dem Rennen: `PostRaceResults.fng`, im Turnier erst die Etappenwertung, dann die Gesamtwertung (0x49ab60, 0x49af90), danach `PostRaceMenu.fng` mit den Knöpfen aus 0x496240. Welcher Knopf anfangs gewählt ist, ist vermutet (Next Race, sonst Continue).

### Spielstand

Beim normalen Spielen je Spielerprofil `nfsu-profiles/profile-<Name>.txt` neben der Exe (`frontend/spielerprofile.md`), ohne Profile `nfsu-career.txt`; eigenes Textformat mit Version und Prüfsumme (Status je Event, Bargeld, Auto, Schwierigkeit, gekaufte und eingebaute Teile). Stände aus Meilenstein 1 ohne Teile laden weiter. Nie im Ordner des Originals. `-career <datei>` nimmt eine andere Datei; im Hintergrundmodus ohne `-career` wird nichts gelesen oder geschrieben.

### Prüfen

- Tests: `career_oracle_run`, `career_playthrough` (Karrierelogik von einer neuen Karriere bis zum Finale auf allen drei Schwierigkeiten, 112 Events, 138 Etappen; die Rennergebnisse sind vorgegeben), `career_playthrough_with_losses`, `career_all_stages_drive` (alle 66 Kombinationen aus Strecke, Richtung und Rennart einmal gefahren), dazu `career_tournament_*`, `career_post_race_screens`, `career_opponent_presets`, `career_rewards_and_unlocks`, `career_locks_and_safety_race`, `career_shop_and_dialog_screens`, `career_hub_buttons`.
- Im Programm: `-autopilot` spielt mit echten Eingaben durch Menüs und Rennen (`engine/autopilot`, `docs/durchspielen.md`). Den früheren gleitenden Prüfpiloten (`-testpilot`), `-autocareer` und die Wertung verlorener Etappen als Sieg gibt es seit dem 07.12.2026 (Karte 3542) nicht mehr.
- Tests, die ein Rennen zu Ende fahren, nehmen den Fahrer des Autopiloten (`tests/pilot_drive.h`) oder die Renn-KI (`-autodrive`). `career_playthrough` ist ein reiner Logiktest mit vorgegebenen Ergebnissen.

### Ein Event ohne Menü (`app/career_direct`)

- `-event-id <n>`: Karriererennen n ohne Menü mit Spielstand aus `-career` und `-difficulty` (auch wenn es noch nicht offen ist). Alle Etappen, Ergebnis verbuchen und speichern, dann Programmende. Man fährt selbst, mit Pausemenü und den Knöpfen nach dem Rennen; mit `-autodrive` fährt die Renn-KI und die Seiten laufen nach 2 s Spielzeit allein weiter.
- Verlangt `-career`, damit nie der echte Spielstand beschrieben wird.

### Bewusste Abweichungen und offen

- Der Prolog läuft (`frontend/karriere-bildschirme.md`); den Überspring-Pfad des Originals gibt es nur noch als Schalter für Tests. Die Story-Filme vor dem ersten Rennen eines Events und nach Sieg oder Niederlage laufen (`app/movie_mode`, `module-movies.md`).
- Time-Trial fährt als Sprint allein.
- Rufsterne der Turniere (`+0x18`) werden beim Annehmen im Briefing geprüft (`module-garage.md` "Rufsterne"). Der Autopilot kauft dafür Optikteile über die Menüs (Karte 3588, `durchspielen.md`).
- Keine Vinyls und Aufkleber (`module-garage.md`), keine Junkman-Teile (Stufe 4, Wahlbildschirm `MU_UG_JunkmanGiveth.fng`), keine Samantha- und Belohnungsbildschirme. "Collect Reward" führt wie "Continue" in den Knotenpunkt.
- Feste Gegnerwertungen 7, 8, 9 (10 Gegnerzeilen) und die Aggressionsklasse wirken nicht; alle Gegner fahren mit den Stufen des Spielers.
- Safety Races behalten die Gegner-Skills aus den Daten (das Original überschreibt sie).
- Der Autotausch läuft über "Trade In" in der Garage (`module-garage.md` "Trading the career car"). MAGAZINES, Statistik und Rangliste stehen (`frontend/karriere-bildschirme.md`).
- **Offen und das größte Risiko für den Durchlauf:** ob ein Mensch die Zeitlimits mit unserer Physik schafft. Zahlen und Stand in `race/zeitfahrten.md`.
- Die KI blieb auf den Sprintstrecken 1102, 1104, 1106, 1107 und 1109 hängen (Route neben der Straße). Seit Karte 3514 fährt sie auf einer Linie aus den Kollisionsdaten und kommt auf allen Strecken an (`race/ki-rennen.md`); mit Verkehr nicht gemessen.
