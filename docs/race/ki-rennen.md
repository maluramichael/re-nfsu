# Rennen: KI-Fahrer über ganze Rennen

Street-race opponents now follow the road network with `OpponentPath` and use the racing line for their performance class. The player's car with ordinary `-autodrive` still uses the line built from collision data. The figures below describe the earlier driver. See [opponent racing lines and actions](../module-dynamics/opponents.md) for the current one.

## KI über ganze Rennen (Karten 3514, 3522)

Test `race_ai_finish_all_tracks` (`tests/test_race_ai_finish.cpp`): alle 16 Rennstrecken in beiden Richtungen, je eine Runde bzw. der ganze Sprint, Spielerauto mit `-autodrive` und drei Gegner, ohne Verkehr. Jeder Wagen muss ins Ziel, höchstens 4 Rücksetzungen je Auto und für alle vier zusammen höchstens 3 plus 1 je km. Eine Schleife setzt ein Auto alle 2 bis 8 s zurück, also Dutzende Male; die Grenze lässt einzelne Unfälle zu. Dauer rund 100 s, darum immer alle 32. `race_ai_knockout_1003r` fährt die Karriere-Events 5 und 10 (Lap Knock Out, 1003 rückwärts, 3 Runden). Diagnose: `NFSU_TEST_AI_TRACK=1003r`, `NFSU_TEST_AI_TRACE=1` (Lage vor jeder Rücksetzung), `NFSU_TEST_AI_WATCH=Teilnehmer,von,bis` (Verlauf in Rennzeit), `NFSU_TEST_AI_CAR=FOCUS` (anderes Spielerauto), `NFSU_TEST_AI_TRAFFIC` und `NFSU_TEST_AI_SEED` (mit Verkehr).

Vorher kamen auf 18 der 32 Strecken nicht alle ins Ziel: 1006, 1006r, 1007, 1007r, 1008, 1008r, 1102r, 1103r, 1104, 1104r, 1106, 1106r, 1107, 1107r, 1108, 1108r, 1109r (bis 285 Rücksetzungen je Auto), dazu 1003r mit dem FOCUS nach 237 s und 10 Rücksetzungen.

| Ursache | Beleg | Behebung |
|---|---|---|
| Zurücksetzen auf den nächsten Routenknoten mit Boden (0x4314a0, Zweig ohne Pfad). Hat der Knoten hinter der Stelle, an der ein Auto hängt, keinen Boden, landet es wieder auf dem davor und fährt in dieselbe Falle | 1006: Knoten 5 (309 m) ohne Boden, alle vier 53- bis 68-mal auf Knoten 4 (1452,1, -278,2); 1008: Knoten 6 (716 m) ohne Boden | KI-Autos setzt `RaceSimulation::reset_racer` auf ihre eigene Linie an ihrer Strecke (festgefahren: 30 m voraus), in der Höhe der Linie, über `Race::request_reset_to`. Rücksetzzonen vom Typ 2 ebenso. Ohne Boden (Sprung) der nächste Eintrag mit Boden. Das Original setzt ein Auto mit Pfad über 0x427f70 auf seinen Pfad, nur ohne Pfad auf den Knoten (Caliko06 `docs/re/reset_causes.md`, "Which function the player's reset runs"). The human player goes to the node of the road network (`rennablauf.md`, "Reset with a road network") |
| `build_line` suchte je Fahrer gierig höchstens 40 m neben der Route und nahm die oberste Fläche | 1008 ab 580 m: beide Fahrbahnen liegen 60 bis 85 m neben der Route, die rechte verlässt bei 820 m die 100 m; 1003 rückwärts bei 705 m: Sprung von der Straße unten (z 40) auf die Brücke (z 52); 1006 bei 275 m: Querversatz 6, 1, 14 m am Rand einer Rücksetzzone | Eine Linie für alle KI-Autos eines Rennens, `build_racing_line` (wie der Prüffahrer, `game/racing_line`) ab dem hintersten Startplatz: Suchbreite 100 m, Boden in Anschlusshöhe, 2,4 m Abstand zu Wänden, 2,5 m zu Rücksetzzonen, freier Anfang (der hinterste Startplatz kann an einer Wand stehen, 1008 rückwärts), auf Rundkursen endet sie quer am Start. Jedes Auto fährt parallel im Abstand seines Startplatzes (höchstens 8 m) und rückt 20 m vor einer Enge an die gemeinsame Linie heran (`AiDriver::follow_line`). Die Querlage kommt aus dem Schnitt der Linie mit der Querachse der Route, weil das Glätten die Stationen auch entlang schiebt (1008 rückwärts am Start um 23 m) |
| `build_racing_line` hielt eine Höhe je Kandidat, die des günstigsten Anschlusses. Der zurückverfolgte Weg konnte über einen anderen Vorgänger kommen und so die Ebene wechseln | 1003 bei (962, 351): z 52 auf 40 in einem Schritt | Höhe je Zustand (Kandidat und Querbewegung). Gilt auch für den Prüffahrer |
| Wandkontakt unter dem Boden. Die Kugeln (r = 1 m, 0,6 m über dem Schwerpunkt) reichen 0,4 m unter die Fahrbahn und trafen die Oberkante von Wänden der Ebene darunter | 1003 auf der Brücke bei (960, 359): Wand 34 reicht von z 38,8 bis 51,5, die Fahrbahn liegt bei 51,7, das Auto fiel in einem Bild von 127 auf 38 km/h; 1105 an der Stirnseite der Sprungrampe bei (1288, -911) | Until 2026-12-27 `resolve_track_contacts` skipped contacts below the centre of mass. Since then walls are tested against the collision hull of the car, which stays above such edges as in the original (`../module-dynamics/contacts.md` "Contact search"), so the rule is gone |
| Sichtprüfung in Höhe des Autos und Ausweichen bis 12 m seitlich | 1106 bei (958, 349): Ziel seitlich auf der Brücke, die Linie darunter | Mit eigener Linie wird in deren Höhe geprüft, ohne seitliches Ausweichen (dann ein Ziel nah auf der Linie) |
| Kurventempo aus der Krümmung der Route | Die Linie liegt bis 80 m neben der Route | Krümmung der eigenen Linie. Since NFS-6975 only for `-autodrive`, opponents take the speeds of the road network ([module-dynamics.md](../module-dynamics/opponents.md#corner-and-brake-limits-of-the-opponents)) |
| Vollgas bei vollem Lenkeinschlag. Die Fahrphysik gibt mit Gas weniger Lenkwinkel frei (0x460a80, Pedalanteil in `Vehicle::steering`), das RX7 schob über die Linie hinaus und streifte Wände | 1001 bei (1845, -757): Lenkung 1,5 s auf Anschlag bei 117 km/h, 10 m neben der Linie; mit FOCUS als Spielerauto 3 statt 48 Rücksetzungen | Reicht der volle Einschlag nicht (Kursfehler über `full_steer_angle`, über 10 m/s), geht die KI vom Gas |

Ergebnis am 07.12.2026 (FPU 24 Bit wie im Spiel), Zielzeit in s und Rücksetzungen je Auto (Spieler RX7, FOCUS, CIVIC, ECLIPSE):

| Strecke | vorwärts | rückwärts |
|---|---|---|
| 1001 | 171/2, 157/0, 155/0, 154/0 | 154/1, 154/0, 159/0, 158/0 |
| 1002 | 119/0, 133/0, 123/0, 142/0 | 126/0, 146/0, 127/0, 138/0 |
| 1003 | 117/1, 104/0, 113/0, 114/0 | 116/1, 112/0, 114/0, 119/0 |
| 1004 | 123/1, 116/0, 127/0, 113/0 | 138/0, 119/0, 120/0, 117/0 |
| 1005 | 122/2, 110/0, 104/1, 119/0 | 128/1, 106/0, 104/0, 108/0 |
| 1006 | 107/1, 102/0, 97/0, 105/0 | 142/0, 100/0, 103/0, 97/0 |
| 1007 | 110/0, 111/0, 107/0, 111/0 | 115/0, 107/0, 100/0, 107/0 |
| 1008 | 110/0, 105/0, 110/0, 102/0 | 110/2, 101/0, 96/0, 102/0 |
| 1102 | 189/3, 141/0, 169/1, 123/0 | 146/1, 170/1, 127/0, 176/1 |
| 1103 | 262/2, 245/1, 207/0, 254/1 | 236/1, 209/0, 206/0, 197/0 |
| 1104 | 281/1, 236/0, 264/1, 223/0 | 220/0, 229/1, 235/0, 235/0 |
| 1105 | 254/0, 236/1, 256/1, 216/0 | 250/2, 241/0, 227/0, 240/0 |
| 1106 | 257/3, 244/1, 204/0, 255/1 | 260/1, 222/1, 259/1, 206/0 |
| 1107 | 287/2, 287/2, 291/2, 268/2 | 273/0, 275/0, 248/1, 273/0 |
| 1108 | 218/0, 186/0, 206/0, 173/1 | 186/0, 187/0, 196/0, 185/0 |
| 1109 | 214/1, 232/0, 203/0, 236/0 | 252/1, 209/0, 233/0, 209/1 |

Zusammen 53 Rücksetzungen in 32 Rennen (24 Bit), höchstens 3 je Auto, 30 davon beim Spielerauto. Die Vergleiche davor liefen einzeln in 53 Bit: ohne die Gasregel 73 (48 beim Spielerauto, höchstens 4 je Auto), mit ihr 57 (31). Ebenfalls in 53 Bit: Eine längere Vorausschau (0,8 statt 0,55 s Fahrzeit) half kaum (71) und ließ das Spielerauto auf 1001 25 statt 15 s von 45 s quietschen (`audio_race_drive`), Lenken nach der Bewegungsrichtung statt der Wagenachse und weniger Lenkverstärkung bei Tempo machten es schlechter; nicht übernommen. Die Rennen reagieren auf die Genauigkeit der FPU, darum stellt der Test sie wie Direct3D im Spiel auf 24 Bit (`race_time_trials` stellt sie im Testlauf ebenfalls um und nicht zurück, alle späteren Fälle laufen dann in 24 Bit).

Lap Knock Out, Events 5 und 10: drei scheiden aus, Sieger nach 301 bzw. 304 s, zusammen zwei Rücksetzungen. Vorher (Karte 3508) wurde der FOCUS auf 1003 rückwärts immer wieder auf Knoten 23 (876,4, 350,5) gesetzt.

Kosten: Die gemeinsame Linie braucht beim Laden eines Rennens 0,4 s (1008 rückwärts, gemessen) bis geschätzt 2 bis 3 s (1107, 8,2 km: 2,0 s gemessen mit 70 m Suchbreite, mit 100 m sind es 1,4-mal so viele Kandidaten, das Glätten überspringt seither unveränderte Punkte). Auf dem Entwicklungsrechner: `race_start_all_tracks` 33 statt 4 s, `career_all_stages_drive` 56 statt 26 s, `race_ai_finish_all_tracks` 87 s, der ganze Testlauf rund 340 bis 440 s statt rund 190 s (der Vergleichslauf ohne diese Karte lief mit funktionierendem Direct3D und anderem FPU-Zustand, die Zahlen sind nur ungefähr vergleichbar). Die Ladezeit unter XP ist nicht gemessen.

Der Prüffahrer der Zeitfahrten nutzt dieselbe `build_racing_line` und in seiner Strahlsuche `resolve_track_contacts`. Die Höhe je Zustand ändert seine Linie dort, wo eine Ebene wechselte, die Kontaktsuche mit der Hülle seine Fahrten; die Zeiten in der Tabelle "Zeiten und Rechnung" sind damit nicht neu gemessen (`race_time_trials` besteht weiter).

Offen:
- Die meisten verbliebenen Rücksetzungen hat das Spielerauto (RX7 mit `-autodrive`, ohne Gummiband). Es pendelt bei 30 bis 120 km/h mit vollem Lenkeinschlag um die Linie und streift Wände (1107 bei (2236, -526), 1001 bei (1845, -757)). Mit FOCUS als Spielerauto sind es 3 statt 48 (vor der Gasregel, 53 Bit). Lenkung und Tempo der KI sind eigene Werte und nicht je Auto abgestimmt (das RX7 hat laut Messfahrt die höchste Querbeschleunigung, 12,3 m/s², liegt also wohl an Lenkwinkel und Lenkgeschwindigkeit).
- Über Lücken (Sprünge) findet `build_racing_line` keinen Anschluss und führt die Linie gerade weiter (1001 bei 3768 bis 3793 m, 1002 bei 3175 bis 3205 m, 1105 bei 2979 bis 3014 m). Ob die KI dort schnell genug für den Sprung ist, prüft nur das Ergebnis; zu langsame Autos fängt die Rücksetzzone vom Typ 3 darunter (wie im Original).
- Mit Verkehr prüft nur `traffic_race_sim` ganze Rennen (1001 und 1102, besteht); die übrigen Strecken sind mit Verkehr nicht gemessen (`NFSU_TEST_AI_TRAFFIC=2`, `NFSU_TEST_AI_SEED=n` fahren den Test mit Verkehr, die Grenzen gelten aber für Rennen ohne).
- `traffic_race_sim` besteht im vollen Testlauf, weil `race_time_trials` die FPU vorher auf 24 Bit stellt und nicht zurücksetzt. Einzeln in 53 Bit traf die KI auf 1102 21 Verkehrsautos (Grenze 18). Der Test sollte die FPU selbst festlegen und `race_time_trials` sie zurückstellen (Sache der Verkehrskarte 3457).
