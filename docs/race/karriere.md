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
- **Turniere** (kind 1): alle Etappen mit denselben Gegnern. Punkte je Platz 8, 6, 4, 2 (0x6ee3c4, Leser 0x5a29c0). Gesamtwertung stabil sortiert (0x5a2ab0), bei Gleichstand steht der Spieler vorn, weil er zuerst angemeldet ist. Sieg (DidPlayerWin 0x5a2f10): jede Etappe beendet und vorn in den Punkten. Gespeichert und verbucht wird erst beim Verlassen; mitten im Turnier aufzugeben verliert das Event. A won event stays won over "Restart Race" and "Restart Tournament" (0x5a2c60, 0x5a2ca0), also if the rerun is lost or left.
- **Andere Events:** in jeder Etappe Erster. Time-Trial: Zeit echt kleiner als `+0x1c[Schwierigkeit]`; die Einheit ist Sekunden (0x4b5fe9 rechnet mit 4000 Ticks je Sekunde um).
- **Gegner:** der Preset-Hash der Gegnerzeile wählt eine Zeile aus 0x30220 (alle 313 Zeilen treffen, 20 Automodelle). Das Auto trägt Lack und Anbauteile des Presets, bekommt das Können `skill[Schwierigkeit]`, Gummiband S (`+0x12c`) und beim Driften den Punktefaktor `+0x13c`.

#### Opponent rating, aggression, safety race skills (NFS-6419)

Read in `Speed.exe` 1.4, tests in `tests/test_opponent_rules.cpp`.

- **Rating of a car** (0x57f2b0): the integral behind the performance class, `physics/ride_rating`. Our values for the 20 tuner cars run from 141 (GOLF, no parts) to 771 (LANCER, all parts with junkman levels). The scale constants of the original are 140 and 771 (0x6f0d58).
- **Opponent row +0x16 = -1** (303 of 313 rows, 0x57f700): if the car without parts is within 5 points of the player's rating, it stays without parts. Otherwise it starts with the player's levels and unique parts, and the search moves the paths 2, 5, 0 and 3 one level at a time, in all 15 combinations, small ones first. The paths 1, 6, 7 and 8 follow with the rounded mean, nitrous (4) stays at the player's level. No match: the tolerance doubles and the search starts again. At the end the car gets the player's performance class.
- **+0x16 = 7, 8 or 9** (ten rows, events 107, 108 and 110 to 113, 0x57f970): the target is 140 + 63.1 points per step, whatever the player drives. The search is the same but starts without parts and does not go back to the player's levels. Nitrous comes from the player. Six of the ten cars come within 9 points of the target. Four have all parts and still stay below it: both S2000 (544 of 582), TJ's CIVIC (604 of 645) and MELISSA's 350Z (560 of 708).
- **Aggression class** (+0x18, 0 to 2, anything else counts as 1; 0x4b420b): it only sets the rank of the Block action (0x77a330: 200, 200, 400). Finder 0x450ec0: not in the first 12 s; the nearest racer behind that drives at least 10 m/s; closer than 50 m and not falling back by 5 m/s or more. The player is blocked when closer than 35 m or when alongside within 30 s, another opponent when alongside within 2 s. The car then moves onto the lane of the follower (0x451230, 1 m per road node). Avoid has rank 300: classes 0 and 1 stop blocking for a car in their way, class 2 (19 rows) keeps blocking.
- **In the engine** the action shifts the path on the road network and is checked in every physics step, together with Pass and Draft: [module-dynamics.md](../module-dynamics/opponents.md#actions-of-the-opponents) (NFS-7020).
- **Safety races** (0x5a1b10): purse and skills follow the smallest open event of another kind (below 50, below 78, up to 113). Each opponent has a skill for easy, every difficulty adds one; only the second opponent of the first band differs.
- **Not covered:** drag races have their own driver and no Block.
- **Races outside the career** (0x4b4380, called at the end of 0x4b4040; NFS-6478): every opponent has aggression class 1 (0x4b42b6) and is tuned to the player like the rows with -1. With two humans at one screen the stronger car counts; our split screen has no opponents, so this case does not come up. Four values could force a fixed rating (0x6f1dc8 for all opponents, 0x6f1dcc to 0x6f1dd4 for the first three), but all are -1 and nothing in the program writes them. `RaceSimulation` does the same for every opponent without an entry of its own in `RaceSetup`.

- **Geld:** neue Karriere = Preisgeld von Event 0 (10000) minus Startauto (MIATA, CarTypeInfo `+0xc7c` = 9500). Nur der Sieg zahlt.
- **Leistungsteile:** neun Pfade, drei Stufen, jede Stufe einzeln. Kategorie je Pfad 0x5a0350, Preis aus 0x34a01, frei erst nach dem Event, das die Stufe als Belohnung nennt (0x5a1550). Turniere verlangen alle freien Stufen (0x5a1fa0, Meldung 0xc00999e5).
- **Safety Races** (120..122): sind nur Turniere offen und die fehlenden Teile teurer als das Bargeld (0x5a2040), öffnet die Karte eines davon (0x5a1850), mit Preisgeld nach Fortschritt (0x5a1b10: 225/300/375, 525/700/825, 2250/3000/3750). Solange es offen ist, sind die anderen Events gesperrt (Meldung 0x9837c6f6; der Schreiber des Merkers hinter 0x4c5f80 ist nicht gelesen, vermutet).
- **Autos und Strecken:** im Schnellrennen gesperrt, bis das belohnende Event gewonnen ist (0x5a1630, 0x5a16f0). Autos mit CarTypeInfo +0xc58 == 0 sind immer frei (0x4bc170). Mit geladenem Spielerprofil gelten die Sperren von Anfang an, ohne Profil (Testschalter) erst mit begonnener Karriere (`frontend/spielerprofile.md`).

### Bildschirme

- `MU_UG_UndergroundMenu.fng`: Bargeld, RACE MAP, CUSTOMIZE, SAVE. RANKINGS öffnet die Rangliste, STATISTICS die Statistik, MAGAZINES die Magazinliste (`frontend/karriere-bildschirme.md`). Nach dem Finale sind auch RACE MAP, SAVE und CUSTOMIZE gesperrt, mit der Meldung 0xb0e803e8.
- `MU_UG_MapScreen.fng`: offene Events mit Rennart, Titel, Runden, Prozent fertig. Der Cursor steht auf einem offenen Safety Race.
- `MU_UG_EventBriefing.fng`: Beschreibung (bei Time-Trial mit Zeitlimit), drei Preisgelder, Auftraggeber mit Porträt (`+0x130` ist der Texturhash `HEAD_*`).
- CUSTOMIZE führt in die Garage (`module-garage.md`). Unter "Performance" liegt eine eigene Darstellung auf `MU_PerformanceStats.fng` (hoch/runter Pfad, links/rechts Stufe). Enter führt wie im Original über die Marken zur Rückfrage (`module-garage.md`, "Brands of a performance part").
- Nach dem Rennen: `PostRaceResults.fng`, im Turnier erst die Etappenwertung, dann die Gesamtwertung (0x49ab60, 0x49af90), danach `PostRaceMenu.fng` mit den Knöpfen aus 0x496240. Welcher Knopf anfangs gewählt ist, ist vermutet (Next Race, sonst Continue).

### Spielstand

Beim normalen Spielen je Spielerprofil `nfsu-profiles/profile-<Name>.txt` neben der Exe (`frontend/spielerprofile.md`), ohne Profile `nfsu-career.txt`; eigenes Textformat mit Version und Prüfsumme (Status je Event, Bargeld, Auto, Schwierigkeit, gekaufte und eingebaute Teile). Stände aus Meilenstein 1 ohne Teile laden weiter. Nie im Ordner des Originals. `-career <datei>` nimmt eine andere Datei; im Hintergrundmodus ohne `-career` wird nichts gelesen oder geschrieben.

### Prüfen

- Tests: `career_oracle_run`, `career_playthrough` (Karrierelogik von einer neuen Karriere bis zum Finale auf allen drei Schwierigkeiten, 112 Events, 138 Etappen; die Rennergebnisse sind vorgegeben), `career_playthrough_with_losses`, `career_all_stages_drive_1` bis `_5` (alle 66 Kombinationen aus Strecke, Richtung und Rennart einmal gefahren, jeder Fall jede fünfte), dazu `career_tournament_*`, `career_post_race_screens`, `career_opponent_presets`, `career_rewards_and_unlocks`, `career_locks_and_safety_race`, `career_shop_and_dialog_screens`, `career_hub_buttons`.
- Im Programm: `-autopilot` spielt mit echten Eingaben durch Menüs und Rennen (`engine/autopilot`, `docs/durchspielen.md`). Den früheren gleitenden Prüfpiloten (`-testpilot`), `-autocareer` und die Wertung verlorener Etappen als Sieg gibt es seit dem 07.12.2026 (Karte 3542) nicht mehr.
- Tests, die ein Rennen zu Ende fahren, nehmen den Fahrer des Autopiloten (`tests/pilot_drive.h`) oder die Renn-KI (`-autodrive`). `career_playthrough` ist ein reiner Logiktest mit vorgegebenen Ergebnissen.

### Ein Event ohne Menü (`app/career_direct`)

- `-event-id <n>`: Karriererennen n ohne Menü mit Spielstand aus `-career` und `-difficulty` (auch wenn es noch nicht offen ist). Alle Etappen, Ergebnis verbuchen und speichern, dann Programmende. Man fährt selbst, mit Pausemenü und den Knöpfen nach dem Rennen; mit `-autodrive` fährt die Renn-KI und die Seiten laufen nach 2 s Spielzeit allein weiter.
- Verlangt `-career`, damit nie der echte Spielstand beschrieben wird.

### Prologue, movies and rewards

- The [prologue](../frontend/karriere-bildschirme.md) runs on a fresh career. Its skip path is available as a test switch. [Story movies](../module-movies.md#order-around-the-briefing) play before the first race of an event and after a win or loss when the event calls for them.
- Accepting a tournament briefing checks its required reputation stars (+0x18), as covered by `reputation_tournament_lock`. The [autopilot](../durchspielen.md) buys visual parts for this through the garage.
- Unique parts from TJ and Samantha, their screens and the order of reward, movie and magazine: [frontend/reward-screens.md](../frontend/reward-screens.md).
- [Trade In](../module-garage.md#trading-the-career-car) exchanges the career car from the garage. [Magazines, statistics and rankings](../frontend/karriere-bildschirme.md) open from the career hub.
- Opponents follow the road network. `race_ai_finish_all_tracks` checks that all cars finish the [sprints and circuits](ki-rennen.md) in both directions, with traffic off.

### Bewusste Abweichungen und offen

- Time-Trial fährt als Sprint allein.
- **Offen und das größte Risiko für den Durchlauf:** ob ein Mensch die Zeitlimits mit unserer Physik schafft. Zahlen und Stand in `race/zeitfahrten.md`.
- Finish coverage with traffic enabled is still partial. `traffic_race_sim` covers tracks 1001 and 1102.
