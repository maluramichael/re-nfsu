# Rennen: KI-Fahrer und Zeitfahrten

## Zeitfahrten

Rennbedingung 2, Karriere-Rennart 4 (Events 7, 15, 26, 47, 68, 77, 97). Stand 07.12.2026: **Keines der Limits ist durch einen Lauf belegt.** Die Regeln sind richtig gelesen, ob die Limits mit unserer Fahrphysik zu schaffen sind, ist offen.

### Regeln des Originals

| Punkt | Verhalten | Beleg |
|---|---|---|
| Limit | `+0x1c[Schwierigkeit]` in Sekunden, gelesen mit der globalen Schwierigkeit | V 0x4b5f59, 0x4b5fe9, 0x6cc9fc = 4000 |
| Zeit | Gesamtzeit ab GO. Sprintstrecken haben eine Runde, die Startlinie setzt die Uhr nicht zurück | V 0x434270, 0x4338c0 |
| Sieg | Zeit echt kleiner als das Limit | V 0x5a2f10 |
| Anzeige | Das HUD zählt die Restzeit herunter (bei uns nicht nachgebaut) | V 0x4a1820 |
| Verkehr | `+0x134` der Eventzeile wählt die Verkehrsstufe; über 0 setzt 0x4b3ac0 auf Sprintstrecken 12 Autos. Events 15, 26, 47 und 97 haben Verkehr, 7, 68 und 77 nicht | V 0x4b5df0, 0x4b3ac0 |

Seit Karte 3457 fährt der Verkehr mit (`module-traffic.md`), außer beim Prüffahrer (`-autodrive`), der ihn nicht sieht. Die Zeiten unten sind ohne Verkehr gemessen. Er macht das Original schwerer, erklärt also nicht, warum unsere Zeiten zu lang sind.

### Was vorher kaputt war

- Startmarker von 1102 rückwärts (Event 7) liegt 5,7 m unter der Straße. Das Auto fiel bei GO und wurde zurückgesetzt. `Race::ground_z` sucht jetzt wie 0x440a40 ein zweites Mal von ganz oben, wenn unter dem Punkt nichts liegt.
- Die Route läuft auf 1102, 1104, 1106, 1107 und 1109 bis rund 50 m neben der Straße und durch Wände. Die KI (`AiDriver`) blieb dort hängen: 15, 68, 77 und 97 kamen nicht ins Ziel, 7 brauchte 149 s.

### Prüffahrer (`game/racing_line`, eigene Regel)

`-autodrive` fährt in Zeitfahrten nicht mehr die KI: Eine Fahrlinie aus den Kollisionsdaten und eine Strahlsuche mit der echten Fahrphysik. Die Planung dauert rund 35 s und hält das erste Rennbild so lange auf. Er kommt auf allen sieben Strecken ohne Zurücksetzen an, fährt aber schlecht (viele Wandkontakte). Seine Zeit ist eine obere Schranke, kein Maß für einen Menschen. Die Suche reagiert auf kleinste Rechenunterschiede: Mit der FPU auf 24 Bit (so stellt Direct3D sie im Spiel ein) braucht Event 7 127,5 s, ohne 136,8 s. Im Spiel mit frischem Spielstand, also ohne Teile, sind es 138,5 s.

### Zeiten und Rechnung

Auto und Teile wie in der Karriere zum jeweiligen Zeitpunkt (MIATA, alle freien und bezahlbaren Stufen). Die Rechnung ist eine perfekte Fahrt auf derselben Linie: volle gemessene Quer- und Bremsbeschleunigung, Gas wie auf ebener Fläche (mit Nitro aus einer zweiten Messfahrt, solange der Vorrat reicht), ohne Wände, Steigungen und Sprünge. Sie ist eine Schätzung auf wenige Prozent, keine untere Schranke.

Stand nach den Physik-Korrekturen der Karte 3474 (07.12.2026), in Klammern der Stand davor:

| Event | Strecke | Nitro | Limit leicht / mittel / schwer | Prüffahrer | Rechnung | Rechnung mit Junkman |
|---|---|---|---|---|---|---|
| 7 | 1102 r | 0 s | 115 / 105 / 95 | 125,9 (127,5) | 111,4 (110,5) | 111,4 (110,5) |
| 15 | 1104 | 2 s | 172 / 162 / 152 | 205,1 (202,2) | 168,0 (166,7) | 162,5 (162,7) |
| 26 | 1105 | 2 s | 170 / 156 / 144 | 212,7 (184,2) | 156,8 (155,5) | 150,8 (151,1) |
| 47 | 1103 r | 2 s | 138 / 128 / 120 | 180,6 (179,8) | 137,3 (136,6) | 134,0 (132,9, RSX) |
| 68 | 1106 | 4 s | 147 / 137 / 127 | 181,0 (182,5) | 143,0 (140,6) | 136,0 (136,2) |
| 77 | 1107 r | 4 s | 159 / 147 / 136 | 224,2 (217,7) | 163,5 (161,4) | 156,0 (156,1) |
| 97 | 1109 | 6 s | 137 / 126 / 117 | 171,3 (167,2) | 129,1 (126,1) | 124,0 (120,5) |

Nach Karte 3508 (`smooth_at` nach Bogenlänge, die Fahrlinie entsteht auf der geglätteten Route): Event 7 Prüffahrer 130,7 s, Rechnung 110,2 s. Die anderen sechs sind nicht neu gemessen.

- **Leicht:** rechnerisch in sechs Events möglich (bei 47 nur um 0,5 %), bei 77 knapp darüber. Ohne Fahrfehler bleiben dort 0,5 bis 8 % Luft.
- **Mittel:** keines, 0,5 bis 11 % darüber (26 und 97 am knappsten).
- **Schwer:** nirgends, 9 bis 20 % darüber, mit Junkman noch 5 bis 17 %.
- Ein anderes freigeschaltetes Auto hilft nicht (nur 77: RX7 162,0 s statt 163,5 s). Der MIATA hat bei uns die höchste Querbeschleunigung.
- Junkman-Teile (Stufe 4) vergibt unser Spiel nicht. Gerechnet sind alle Belohnungen der vorher gewonnenen Events; ob man im Original je Event nur eines wählt (`MU_UG_JunkmanGiveth.fng`), ist ungeprüft.
- Der Prüffahrer reagiert auf kleinste Rechenunterschiede (Strahlsuche), seine Zeiten schwanken zwischen zwei Physikständen um bis zu 15 %. Für den Vergleich zählt die Rechnung.

### Wo die Physik zu langsam sein kann

Da ein Mensch im Original die schweren Limits trotz Verkehr schaffen soll (Annahme), fehlt uns vermutlich Tempo. Karte 3474 hat PhysicsMover 0x4774a0 und alles Gerufene auf Anweisungsebene mit dem Nachbau verglichen (Liste und Adressen in `module-dynamics.md`). Gefunden und behoben: der Faktor 1.05 gilt bei keinem Auto (CarTypeInfo+0xd8 = 0), die Ruhedämpfung ist unter Gas aus (0x477729), Längskraftprojektion am gelenkten Rad (0x478570), Achsaufteilung beim Startimpuls (0x46e020), Rückschaltgrenze (0x46e5b0), Nitro-Moment aus 0x6fff34, Halten vor dem Start über den Impuls (0x477e09) und die Drift-Kupplung (0x461773). **Keine dieser Abweichungen macht das Auto schneller.** Anfahren etwas langsamer (SKYLINE mit Teilen 3,72 statt 3,57 s auf 60 mph), Kurvengriff und Bremsen praktisch gleich, die Rechnung für Event 7 von 110,5 auf 111,4 s. Seit Karte 3524 gelten auch die Beläge 12 bis 28 aus 0x6ef2f0; davor griff der Nachbau dort eher zu fest als zu schwach.

Der Antritt bleibt hinter dem geloggten Lauf aus Caliko06 `docs/re/accel.md` (nach 1 s 7,6 gegen 9,9 m/s). Die Kette Rad- und Motordrehträgheit, Kupplung, Haftzweig stimmt mit dem Code überein und kostet im 1. Gang rund 28 % des Radmoments; das Modell in accel.md, das den Lauf trifft, rechnet ohne Drehträgheit. Der Lauf ist kein Beleg für das ausgelieferte Spiel: accel.md Abschnitt 6 nennt den Referenzlauf des ausgelieferten Spiels (unter Wine) als ausstehend, und laut `feel_patch_plan.md` läuft der "Original mode" des Browser-Ports mit denselben Patches und ist nicht das ausgelieferte Spiel. Damit gibt es für keine der drei Größen (Antritt, Kurvengriff, Bremsen) eine belastbare Messung des Originals; Kurvengriff und Bremsen zählen in der Rechnung am meisten. Nicht noch einmal geprüft: Lenkgrenze und Lenkgeschwindigkeit (0x460a80, 0x460de0) und die Reihenfolge in 0x46abd0. Auf 1109 (rund 2200 m) wirft die Landung auf einer Rampe das Auto außerdem mit bis zu 17,6 m/s nach oben (ungeprüft, ob das Original das auch tut).

Test: `race_time_trials` (Standard Event 7; `NFSU_TEST_TIME_TRIALS=all` fährt alle sieben und gibt die Tabelle aus, rund 6 Minuten).

## KI über ganze Rennen (Karten 3514, 3522)

Test `race_ai_finish_all_tracks` (`tests/test_race_ai_finish.cpp`): alle 16 Rennstrecken in beiden Richtungen, je eine Runde bzw. der ganze Sprint, Spielerauto mit `-autodrive` und drei Gegner, ohne Verkehr. Jeder Wagen muss ins Ziel, höchstens 4 Rücksetzungen je Auto und für alle vier zusammen höchstens 3 plus 1 je km. Eine Schleife setzt ein Auto alle 2 bis 8 s zurück, also Dutzende Male; die Grenze lässt einzelne Unfälle zu. Dauer rund 100 s, darum immer alle 32. `race_ai_knockout_1003r` fährt die Karriere-Events 5 und 10 (Lap Knock Out, 1003 rückwärts, 3 Runden). Diagnose: `NFSU_TEST_AI_TRACK=1003r`, `NFSU_TEST_AI_TRACE=1` (Lage vor jeder Rücksetzung), `NFSU_TEST_AI_WATCH=Teilnehmer,von,bis` (Verlauf in Rennzeit), `NFSU_TEST_AI_CAR=FOCUS` (anderes Spielerauto), `NFSU_TEST_AI_TRAFFIC` und `NFSU_TEST_AI_SEED` (mit Verkehr).

Vorher kamen auf 18 der 32 Strecken nicht alle ins Ziel: 1006, 1006r, 1007, 1007r, 1008, 1008r, 1102r, 1103r, 1104, 1104r, 1106, 1106r, 1107, 1107r, 1108, 1108r, 1109r (bis 285 Rücksetzungen je Auto), dazu 1003r mit dem FOCUS nach 237 s und 10 Rücksetzungen.

| Ursache | Beleg | Behebung |
|---|---|---|
| Zurücksetzen auf den nächsten Routenknoten mit Boden (0x4314a0, Zweig ohne Pfad). Hat der Knoten hinter der Stelle, an der ein Auto hängt, keinen Boden, landet es wieder auf dem davor und fährt in dieselbe Falle | 1006: Knoten 5 (309 m) ohne Boden, alle vier 53- bis 68-mal auf Knoten 4 (1452,1, -278,2); 1008: Knoten 6 (716 m) ohne Boden | KI-Autos setzt `RaceSimulation::reset_racer` auf ihre eigene Linie an ihrer Strecke (festgefahren: 30 m voraus), in der Höhe der Linie, über `Race::request_reset_to`. Rücksetzzonen vom Typ 2 ebenso. Ohne Boden (Sprung) der nächste Eintrag mit Boden. Das Original setzt ein Auto mit Pfad über 0x427f70 auf seinen Pfad, nur ohne Pfad auf den Knoten (Caliko06 `docs/re/reset_causes.md`, "Which function the player's reset runs"). Der menschliche Spieler behält den Knoten |
| `build_line` suchte je Fahrer gierig höchstens 40 m neben der Route und nahm die oberste Fläche | 1008 ab 580 m: beide Fahrbahnen liegen 60 bis 85 m neben der Route, die rechte verlässt bei 820 m die 100 m; 1003 rückwärts bei 705 m: Sprung von der Straße unten (z 40) auf die Brücke (z 52); 1006 bei 275 m: Querversatz 6, 1, 14 m am Rand einer Rücksetzzone | Eine Linie für alle KI-Autos eines Rennens, `build_racing_line` (wie der Prüffahrer, `game/racing_line`) ab dem hintersten Startplatz: Suchbreite 100 m, Boden in Anschlusshöhe, 2,4 m Abstand zu Wänden, 2,5 m zu Rücksetzzonen, freier Anfang (der hinterste Startplatz kann an einer Wand stehen, 1008 rückwärts), auf Rundkursen endet sie quer am Start. Jedes Auto fährt parallel im Abstand seines Startplatzes (höchstens 8 m) und rückt 20 m vor einer Enge an die gemeinsame Linie heran (`AiDriver::follow_line`). Die Querlage kommt aus dem Schnitt der Linie mit der Querachse der Route, weil das Glätten die Stationen auch entlang schiebt (1008 rückwärts am Start um 23 m) |
| `build_racing_line` hielt eine Höhe je Kandidat, die des günstigsten Anschlusses. Der zurückverfolgte Weg konnte über einen anderen Vorgänger kommen und so die Ebene wechseln | 1003 bei (962, 351): z 52 auf 40 in einem Schritt | Höhe je Zustand (Kandidat und Querbewegung). Gilt auch für den Prüffahrer |
| Wandkontakt unter dem Boden. Die Kugeln (r = 1 m, 0,6 m über dem Schwerpunkt) reichen 0,4 m unter die Fahrbahn und trafen die Oberkante von Wänden der Ebene darunter | 1003 auf der Brücke bei (960, 359): Wand 34 reicht von z 38,8 bis 51,5, die Fahrbahn liegt bei 51,7, das Auto fiel in einem Bild von 127 auf 38 km/h; 1105 an der Stirnseite der Sprungrampe bei (1288, -911) | `resolve_wall_contacts` übergeht Kontakte unterhalb des Schwerpunkts. Im Spiel ist das Auto ein Körper über dem Boden (GJK, 0x4655f0..0x46a930), der solche Kanten nicht erreicht. Gilt für alle Autos |
| Sichtprüfung in Höhe des Autos und Ausweichen bis 12 m seitlich | 1106 bei (958, 349): Ziel seitlich auf der Brücke, die Linie darunter | Mit eigener Linie wird in deren Höhe geprüft, ohne seitliches Ausweichen (dann ein Ziel nah auf der Linie) |
| Kurventempo aus der Krümmung der Route | Die Linie liegt bis 80 m neben der Route | Krümmung der eigenen Linie |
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

Der Prüffahrer der Zeitfahrten nutzt dieselbe `build_racing_line` und in seiner Strahlsuche `resolve_wall_contacts`. Die Höhe je Zustand ändert seine Linie dort, wo eine Ebene wechselte, die Regel für Wandkontakte unter dem Schwerpunkt seine Fahrten; die Zeiten in der Tabelle "Zeiten und Rechnung" sind damit nicht neu gemessen (`race_time_trials` besteht weiter).

Offen:
- Die meisten verbliebenen Rücksetzungen hat das Spielerauto (RX7 mit `-autodrive`, ohne Gummiband). Es pendelt bei 30 bis 120 km/h mit vollem Lenkeinschlag um die Linie und streift Wände (1107 bei (2236, -526), 1001 bei (1845, -757)). Mit FOCUS als Spielerauto sind es 3 statt 48 (vor der Gasregel, 53 Bit). Lenkung und Tempo der KI sind eigene Werte und nicht je Auto abgestimmt (das RX7 hat laut Messfahrt die höchste Querbeschleunigung, 12,3 m/s², liegt also wohl an Lenkwinkel und Lenkgeschwindigkeit).
- Über Lücken (Sprünge) findet `build_racing_line` keinen Anschluss und führt die Linie gerade weiter (1001 bei 3768 bis 3793 m, 1002 bei 3175 bis 3205 m, 1105 bei 2979 bis 3014 m). Ob die KI dort schnell genug für den Sprung ist, prüft nur das Ergebnis; zu langsame Autos fängt die Rücksetzzone vom Typ 3 darunter (wie im Original).
- Mit Verkehr prüft nur `traffic_race_sim` ganze Rennen (1001 und 1102, besteht); die übrigen Strecken sind mit Verkehr nicht gemessen (`NFSU_TEST_AI_TRAFFIC=2`, `NFSU_TEST_AI_SEED=n` fahren den Test mit Verkehr, die Grenzen gelten aber für Rennen ohne).
- `traffic_race_sim` besteht im vollen Testlauf, weil `race_time_trials` die FPU vorher auf 24 Bit stellt und nicht zurücksetzt. Einzeln in 53 Bit traf die KI auf 1102 21 Verkehrsautos (Grenze 18). Der Test sollte die FPU selbst festlegen und `race_time_trials` sie zurückstellen (Sache der Verkehrskarte 3457).
- Belegt gegen das Original ist nur der Zweig des Zurücksetzens. Die Linie selbst ist eine eigene Regel, die KI des Spiels fährt auf dem Straßennetz (0x34121/22).
