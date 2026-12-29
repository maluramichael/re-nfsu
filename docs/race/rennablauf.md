# Rennen: Ablauf, Start, Lap Knock Out

XP-Engine. Stand 30.11.2026.

Das Paket liest alles, was ein Rennen braucht (Route, Zonen, Startmarker aus `TRACKB<id>.lzc`, die Streckenliste aus `Global/GLOBALB.BUN`, die Karriere-Events aus `FrontEnd/FrontB.lzc`), und baut daraus den Rennablauf von Speed.exe nach: Startaufstellung, Countdown, Grenzen (Start, Zwischenzeiten, Ziel), Rundenzählung, Platzierung, Falschfahrt, Rücksetzzonen und Zurücksetzen auf die Route. Dazu kommt ein einfacher KI-Fahrer, der der Route folgt. Das Paket kennt kein Fahrzeugmodell und kein D3D: Autos werden über `VehicleState` (Position, Richtung, Geschwindigkeit) gemeldet, die KI gibt `DriveControls` zurück.

Markierung wie in den Caliko06-Notizen: **V** = im Code von Speed.exe gelesen (Adresse) oder in den Dateien nachgemessen, **I** = abgeleitet, **U** = offen. Gelesen wurden das Dekompilat von Caliko06 (`census/ghidra/decomp_*.c`, Klon bei Commit 78f6fc3) und zur Prüfung das Speicherabbild der eigenen Installation (Konstanten, Zeichenketten, Disassembly mit capstone 5.0.1).

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/assets/track_data.h/.cpp` | `TrackData` (Route, Knoten, Zonen, Marker), `TrackInfo` (Streckenliste), `CareerEvent` (Karriere). Nur Leser, keine Logik. |
| `engine/game/route.h/.cpp` | `Route`: Projektion auf die Route (Strecke, Anteil, Richtung, Querabstand), Punkt bei Strecke, Rundkurs-Wicklung, Rückwärts. `RouteCursor` wie `TrackPath::UpdateCursor`. |
| `engine/game/vehicle_state.h` | Schnittstelle zum Fahrzeug: `VehicleState`, `DriveControls`. |
| `engine/game/race.h/.cpp` | `Race`: Zustandsmaschine Grid, Countdown, Running, Finished, Ereignisse. |
| `engine/game/ai_driver.h/.cpp` | `AiDriver` (Linie folgen, Kurvengeschwindigkeit, Festfahren lösen, Rücksetzzonen meiden) und `KinematicCar` (Einspurmodell als Test- und Platzhalterauto). |
| `tests/test_race.cpp` | 17 Testfälle gegen die echten Dateien, siehe unten. |

## Lenkung und Ausscheiden

`DriveControls::steer` ist über den Kurswinkel festgelegt: positiv vergrößert `atan2(y, x)` (gegen den Uhrzeigersinn von +z gesehen). Links und rechts sind absichtlich nicht benannt, weil die Händigkeit der Darstellung in dieser Engine noch nicht geprüft ist (`Mat4::look_at` ist linkshändig, die Welt z-oben). Test `race_ai_steer_sign` belegt die Richtung mit `KinematicCar`.

`race.retire(i, grund)` lässt einen Teilnehmer ausscheiden (Drag: 6 Motorschaden, 7 Totalschaden): er gilt als im Ziel, bekommt den letzten freien Platz, steht in der Rangfolge hinten, `RacerStatus::retired` trägt den Grund, Ereignis `RaceEventType::Retired`.

## Rennablauf (nachgebaut)

| Schritt | Verhalten | Beleg |
|---|---|---|
| Rundenziel | `laps`, offene Strecken immer 1 | V 0x434270 |
| Grenzen vorwärts | Start (Marker oder 5 %), Split 1 (+33), Split 2 (+66), Split 3 nur mit Marker, Ziel: offen Marker oder Start + 95, Rundkurs = Start | V 0x434810, Konstanten 0x6ccd84 = 33, 0x6ccd80 = 66, 0x6ccd7c = 95 |
| Grenzen rückwärts | BackwardStartLine (mit Zielauswahl `[0x78a340]`), Split 3, Split 2 (+33), Split 1 (+66), BackwardFinishLine | V 0x434902..0x4349aa |
| Grenze aus Marker | Marker auf die Route projiziert, Prozent; Werte über 100 werden um 100 verringert | V 0x434640 |
| Überfahrt | beide Abstände zur Grenze auf Rundkursen nach ±50 gewickelt; verworfen, wenn der neue Abstand über 25 liegt; vorwärts: vorher < 0, jetzt >= 0 | V 0x433650, 0x6ccabc = -50, 0x6cc93c = 50, 0x6ccb18 = 25 |
| Runden | Ziel vorwärts: Runde +1, bei neuem Höchstwert neue Runde; Ziel rückwärts: Runde -1, Höchstwert bleibt; Checkpoint = Grenze + Runde * 5 | V 0x4338c0 (Disassembly 0x433958..0x433999) |
| Startwerte | Runde -1, Höchstwert 0; bei GO Checkpoint-Höchstwert 0, offene Strecken Runde 0 | V 0x4333c0, 0x434b50 |
| Folge | Rundkurs mit n Runden braucht n + 1 Überfahrten der Linie (Startplätze stehen dahinter); Sprint endet an der ersten Zielüberfahrt | Test `race_laps_closed_1001`, `race_sprint_synthetic` |
| Fortschritt | Runde + Anteil seit der Ziellinie (in [0, 1)) | V 0x434a10, 0x4338c0 Ende |
| Platzierung | beide im Ziel: nach Zielplatz, sonst nach Fortschritt | V 0x434ed0 |
| Countdown | 3, 2, 1 je 0,9 s (1,0 s bei `[0x78a368]`), dann GO | V 0x434d10, 0x6b79e0 = 0.9, 0x6cc7ac = 3 |
| Startaufstellung | Marker mit Ordnungszahl 0..n-1; fehlt einer: Reihen bei 100 + 17 * (k / 2) m, seitlich +3 / -3 entlang (ty, -tx); Bodenabfrage ersetzt z | V 0x422580, 0x443c90, 0x6b7c34/2c/30 |
| Falschfahrt | Zonen 0..3 zuerst; Kurs mehr als 110 Grad neben der Routenrichtung (10 Grad Zuschlag, solange schon falsch); über 10 mph muss auch die Bewegungsrichtung abweichen, darunter bleibt der Zustand | V 0x430e00, 0x6b7b08 = 110, 0x6b7b10 = 10, 0x6cc9f0 = 2.237, 0x6b7b14 = 10; Zustand des letzten Bildes kommt aus player+0x4ac (V 0x430737) |
| Reset with a road network | the node of the road the driver follows: middle of the road, height of the node (no look at the ground), direction of the race at the node; so the car stays on its level where a track runs over itself | V 0x4314a0, 0x427f70, 0x4422b0; the driver's node (driver+0x3d8) 0x44abc0, 0x44ac10, followed in 0x44cf30, looked up anew in 0x44adc0 |
| Reset without a road network | nearest node of the route (x and y) with ground below z = 99999, direction = route at the car | V 0x4314a0, 0x47c34f8d |
| Speed after a reset | forward speed (car+0x3d0, not below 0) times the cosine between car and route (not below 0), at most 8 m/s (0x700d58); the same for the computer's cars and in drag. A zone of type 3 always gives 8 m/s. Without a road network 0 | V 0x4314e7..0x431551, 0x4265ad..0x426621, 0x427f24 |
| What rolls after a reset | the car state is cleared, then velocity = forward axis times (speed + 0.1), every wheel turns at speed / radius, gear neutral | V 0x427c50, 0x5673e0 |

## Lap Knock Out

Rennbedingung 3 (`[0x78a30c]` in der Zählung von Caliko06). Die Karriere setzt sie für die Rennart 5 (V 0x4b5df0), das Schnellrennen immer zusammen mit 3 Runden (V 0x4b4e60). Alle Karriere-Events dieser Art haben 3 Runden und 3 Gegner (F: FrontB, Events 5, 10, 24, 31, 39, 49, 58, 60, 72, 84, 91, 103).

| Schritt | Verhalten | Beleg |
|---|---|---|
| Auslöser | Nach der Wertung des Bildes: Hat ein Teilnehmer gerade eine neue Runde abgeschlossen (Rekord +0xd) und ist Runde + Platz gleich der Teilnehmerzahl, ist das Feld hinter ihm dran | V 0x435570, Block 0x4356dc..0x435756 |
| Ausscheiden | Jeder noch Fahrende hinter ihm: Zustand 3, Platz = aktueller Platz | V 0x435750, 0x4350d0 |
| Folge bei vier Autos | Runde 1: der Vierte, sobald der Dritte über die Linie ist. Runde 2: der Dritte. Runde 3: der Zweite, der Führende hat das Rundenziel und bekommt den kleinsten freien Platz | V 0x435a17, 0x435bd0 |
| Spieler scheidet aus | Meldung "You were knocked out!" (0xc246a543), Eingabe aus, Rennende; in der Ergebnisliste steht "Knocked Out" (0x5d82dba2) statt der Zeit; verloren | V 0x4350d0, 0x49d5b0 |
| Gegner scheidet aus | Blinkt 2 s (car+0x888 = 2.0 aus 0x6b7b58) und wird dann nicht mehr gezeichnet (car+0x8a8, Zeichenfilter 0x570b90) | V 0x4350d0, 0x570b90 |

Eigene Annahmen: Ausgeschiedene Gegner stoßen sofort nicht mehr an, nach den 2 s ruht ihre Fahrphysik, und sie fehlen auf der Karte. In der Wertung stehen sie hinter allen Fahrenden. Die Platzzahl im HUD zählt nur die Verbliebenen (V Rennen +0x24 minus Zustand 3).

Tests: `race_lap_knockout` (Reihenfolge, Plätze, eingefrorene Runden, Karrierewertung), `race_lap_knockout_sim` (Event 103 mit Fahrphysik: drei scheiden aus, einer gewinnt).

## Start (Karte 3508)

Auf 1003 vorwärts (erstes Rennen der Karriere) drehten sich nach LOS drei von vier Autos quer, fuhren rückwärts, meldeten Falschfahrt und wurden nach 8 s 30 m voraus zurückgesetzt. Der Fehler steckte schon in v0.1.0.

Ausgeschlossen: Startplätze und Blickrichtung (Marker 90,0 Grad, Route 90,0 Grad), Boden (alle Räder unten, Höhe ruhig), Halten im Countdown (0,2 km/h mit Handbremse), Startlinie (Startplätze bei 39,27 %, Linie bei 39,35 %, also 2,7 m davor, wie gewollt).

| Strecke | Ursache | Behebung |
|---|---|---|
| 1003 vorwärts | `Route::smooth_at` setzte den Kurvenparameter gleich dem Streckenanteil des Teilstücks. Auf dem 75 m langen Stück am Start zwischen kurzen Nachbarn läuft eine gleichmäßige Catmull-Rom-Kurve sehr ungleich schnell: Der Punkt lag 8 bis 12 m hinter `at()`. Bei 8 m Vorausschau lag der Zielpunkt der KI hinter dem Auto, die Lenkung stand schon im Countdown auf Anschlag. | `smooth_at` teilt jetzt nach Bogenlänge der Kurve auf (Tabelle mit 16 Stützstellen je Teilstück). Form der Kurve und Basis bleiben. Abstand in Fahrtrichtung zu `at()` vorher bis 16 m auf den Rundkursen, jetzt auf allen 16 Strecken höchstens 1,5 m. |
| 1008 rückwärts | `AiDriver::build_line` fand rund 560 m vor dem Start keinen vom vorigen Punkt erreichbaren freien Punkt und lief mit dem letzten Versatz (+40 m) auf Punkten ohne Boden weiter. Von dort ist nichts erreichbar, die Linie fing sich erst in einer Tasche hinter der Straßenwand und lag am Start 17 m neben der Fahrbahn. Die Autos fuhren nach LOS gegen die Wand. Ebenfalls schon vor der Karte. | In einer Sackgasse setzt `build_line` neu an der freien Stelle an, die der eigenen Spur am nächsten liegt (ohne Erreichbarkeit). |
| 1106 vorwärts | Feste Spuren +1,5 / -1,5 m: Je zwei Gegner teilten sich eine Spur, das Spielerauto mit `-autodrive` fuhr 1,5 m daneben. Nach LOS schoben sich die Nachbarn (über 170 Autokontakte in 5 s), das Spielerauto drehte sich bei 80 km/h und wurde zurückgesetzt. Trat erst nach der Behebung für 1003 auf; vorher ging der Start mit denselben Spuren ohne Zurücksetzen. | Jedes KI-Auto fährt auf der Spur seines Startplatzes (Abstand quer zur Route, höchstens 8 m). |

Alle drei Regeln sind eigene (die KI des Spiels fährt auf dem Straßennetz). Test `race_start_all_tracks`: 16 Strecken in beiden Richtungen mit vier Autos, je 5 s nach LOS mindestens 15 km/h und 10 m auf der Route vorwärts, in den ersten 10 s keine Falschfahrt und kein Zurücksetzen. Gemessen nach der Behebung: mindestens 24 km/h und 17 m (1008 vorwärts, enge Kurve nach dem Start), sonst meist 60 bis 100 km/h und 45 bis 75 m. Vorher scheiterten 1003 vorwärts und 1008 rückwärts. `route_smooth_follows_distance` prüft den Abstand von `smooth_at` zu `at()`. `NFSU_TEST_START_TRACE=1003` (oder `1003r`) gibt den Verlauf der ersten 20 s je Auto aus.

Nebenwirkungen (Vergleich mit dem vollen Testlauf davor): `race_sim_1001` Autokontakte 346 auf 5, Wandkontakte 938 auf 586, Spieler 199,9 auf 166,2 s; `race_sim_1102` Autokontakte 586 auf 172, Spieler 199,1 auf 147,9 s, Rücksetzungen zusammen 6 auf 8 (CIVIC 0 auf 4). Zeitfahrt Event 7 siehe `race/zeitfahrten.md`. Kein Test prüft diese Werte.

Offen nach Karte 3508 (erledigt mit den Karten 3514 und 3522, `race/ki-rennen.md`): 1006 vorwärts kam keine KI ins Ziel, `build_line` lief auf 1008 rückwärts ohne Boden und nahm die oberste Fläche, ganze Rennen gab es nur für 1001 und 1102. Die Falschfahrt-Erkennung ist weiter nicht eigens untersucht.

## Abweichungen vom Original

- Route als Polylinie statt Spline (Basis 0x59c850 nicht nachgebaut). Für die KI gibt es zusätzlich `smooth_at` (Catmull-Rom mit der Basis von 0x59c850, nach Bogenlänge aufgeteilt, I).
- `RouteCursor` sucht wie 0x443a10 nur in der Nachbarschaft, fällt aber zusätzlich auf die globale Suche zurück, wenn der Treffer am Fensterrand liegt (das Spiel geht je Bild höchstens einen Knoten weiter).
- `reset_pose` skips nodes in reset zones (otherwise the next reset follows at once) and nodes without road within 1 m.
- `reset_speed` (`engine/game/road_reset.cpp`) works out the speed, `RaceSimulation::handle_events` hands it to `Vehicle::reset` for every reset, also for our own ones of cars that hang or fell out (NFS-6960, tests `road_reset_speed`, `road_reset_rolls_on`, `road_reset_rolls_on_simple_physics`). Own choices: a car that stands before the reset stands after it (the original gives it 0.1 m/s), and a course without a road network keeps the speed too.
- The original keeps the node of the driver from frame to frame. `road_reset_node` (`engine/game/road_reset.cpp`) looks it up at the reset: the closest node in space within 100 m along the route of the place where the car is counted, else the closest of all (NFS-6953, tests `road_reset_keeps_level_1308`, `road_reset_keeps_level_drift_tracks`). After such a reset the `RouteCursor` goes on from where it was; a global search in x and y could take the other level.
- KI-Autos in `RaceSimulation` werden auf ihre eigene fahrbare Linie zurückgesetzt, nicht auf einen Routenknoten (`race/ki-rennen.md`). Das entspricht dem Zweig von 0x4314a0 mit Pfad (0x427f70), nur ist der Pfad hier die eigene Linie statt des Straßennetzes.
- Nach einem Reset ist der Teilnehmer 2 s gegen weitere Resets gesperrt, aus Zonen wie über `request_reset` (I aus 0x6b7b5c = 2.0, das 0x4314a0 in car+0x888 schreibt). `request_reset` meldet dann `false`.
- A car that falls through the world goes back to the route (own rule, `RaceSimulation::fell_out`): it falls faster than 25 m/s, no wheel touches the ground and no road lies within 10 m below it. Without the look at the road, every jump that lands faster than 25 m/s was stopped dead just before it landed, for example behind the crest of 1206 above about 240 km/h (NFS-6405, test `drag_jump_is_no_fall`).
- `AiDriver::wants_reset` gilt erst, wenn das Auto 1 s lang mehr als 20 m neben Route und eigener Linie ist (eigene Wahl; ohne Mindestdauer und Routenabstand würde ein Auto direkt nach dem Umsetzen in einer Ausweichstrecke sofort wieder als verloren gelten).
- Falschfahrt: Die Zusatzbedingung car+0x3cc < 4 beim ersten Auslösen (0x430f80) ist weggelassen, Bedeutung U.
- The opponents drive on the road network with the actions of the original, also when they back out (`module-dynamics.md`, "Actions of the opponents"). The player's car with `-autodrive` has a driving logic of its own (a point ahead, the speed from the curvature). Of the original it only has the values for backing out, 1.3 s and not again for 6 s. The limit of 20 m beside the line that asks for a reset holds for both (ai_stuck.md).
- Zeitfahrten fahren als Sprint allein und ohne Restzeitanzeige (siehe `race/zeitfahrten.md`, ebenso Lap Knock Out oben). Verkehr: `module-traffic.md`. Drift, Drag und Aufholhilfe: `drift/`, `module-drag.md`, `rubber_band.h`.

## Tests (`tests/test_race.cpp`, alle bestanden)

`race_track_infos` (31 Strecken, +0x69), `race_all_tracks_load` (alle 31 TRACKB, Routen, Knotenstrecke, Zonen, Startaufstellung), `race_markers_1001` (Namen, Winkel, Startplätze hinter der Linie, Grenzen 0,25 / 35,90 / 66,43 %), `race_route_wrap_1001` (Länge 4410,57 m, stetig über Knoten 0, rückwärts), `race_laps_closed_1001` (Countdown, 2 Runden = 3 Überfahrten, Rundenzeit, Checkpoints 1 2 5 6 7 10), `race_backward_crossing_1001`, `race_jump_not_counted_1001` (25-%-Fenster), `race_sprint_synthetic` (Standardgrenzen 5 / 38 / 71 / 100, Rückfall-Aufstellung), `race_wrong_way_1001`, `race_ranking_1001`, `race_reset_pose_1001`, `race_ai_lost_reset_1001` (Meldung nach 1 s, Sperre, Ruhe nach dem Umsetzen), `race_ai_steer_sign`, `race_ai_lap_1001` (zwei KI-Autos, eine Runde), `race_all_tracks_drive` (16 Strecken, beide Richtungen, Fahrt auf der Route bis ins Ziel), `race_ai_all_tracks` (KI auf 16 Strecken mit Spur +1,5 oder -1,5 und `wants_reset`, 80 bis 198 s je Rennen; je ein Zonen-Reset auf 1006 und 1107), `race_career_events`. In `tests/test_race_start.cpp`: `route_smooth_follows_distance`, `race_start_all_tracks` (Abschnitt "Start"). In `tests/test_race_ai_finish.cpp`: `race_ai_finish_all_tracks`, `race_ai_knockout_1003r` (`race/ki-rennen.md`).

## Offene Punkte

- **Rücksetzzonen auf der Route.** Auf mehreren Strecken schneidet die Route Ecken von Typ-2-Zonen (bis 2 m neben der Sehne), auf TRACKB1102 liegt Knoten 12 und auf TRACKB1107 Knoten 54 mitten in einer. Der Code (0x430e00, 0x44b631, 0x427ed0) setzt jedes Auto zurück, das hineinfährt. Vermutung (I): Die Zonen liegen im Spiel hinter Absperrungen der Kollision, und Spieler wie KI (Straßennetz) fahren nicht über die Routenknoten. Prüfen, sobald die Kollision da ist. Bis dahin `RaceConfig::zone_resets = false` setzen oder die KI mit `&track` bauen (weicht bis 20 m aus; auf 1006 und 1107 bleibt je ein Reset).
- Bedeutung von `[0x78a2ec]` (Auswahl der Zonen beim Spieler) und des KI-Gegenstücks (virtueller Aufruf +0x40) ist nur aus den Daten erschlossen (Richtung).
- **KI auf 1003 rückwärts** (Lap Knock Out, Events 5 und 10): Vorher brauchte der Dritte 198 s für die erste Runde. Großteils dieselbe Ursache wie der Start auf 1003 vorwärts (`smooth_at` lag auf 1003 bis 16 m daneben). Gemessen am 07.12.2026 mit `-mode race -track 1003 -reverse -laps 1 -autodrive`: vor Karte 3508 48 Rücksetzungen, zwei Autos im Ziel (191 s und 329 s); danach drei Autos in 123 bis 132 s, der FOCUS hing auf Knoten 23 (876,4, 350,5). Behoben mit Karte 3514 (`race/ki-rennen.md`): alle vier in 105 bis 129 s.
- Zonentypen 4, 5, 8, 9; TrackInfo +0x68, +0x6a, +0x74, +0x7c..+0x98.
- Zeitmessung des Spiels (Ticks zu 0,25 ms, 0x6cca38) ist durch Sekunden ersetzt. Split times: `module-hud.md`.
- Bodenhöhe: Ohne `GroundSource` behalten Startplätze die Markerhöhe und Rücksetzungen die Autohöhe. Die Route selbst ist eben (z = 0), daher kennt die KI keine Höhe.
