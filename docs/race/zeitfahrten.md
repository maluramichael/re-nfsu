# Rennen: Zeitfahrten

## Zeitfahrten

Rennbedingung 2, Karriere-Rennart 4 (Events 7, 15, 26, 47, 68, 77, 97). Stand 27.12.2026 (Karte 3474): **Mit dem Autopiloten ist jedes Limit auf jeder Schwierigkeit erreichbar, auch mit dem Serienauto** (Abschnitt "Messung mit dem Autopiloten"). Ob ein Mensch es schafft und ob das Original dieselben Zeiten fährt, ist nicht gemessen.

### Messung mit dem Autopiloten (27.12.2026)

The autopilot (`engine/autopilot/road_planner`) drives the time trials with copies of its car and the real physics (`docs/durchspielen.md`, "Wie er fährt"). The older numbers further down (`-autodrive` driver and the calculation) are far above these: that driver is a weaker line follower, not the physics limit. Measured with `pilot_event` (`NFSU_PILOT_CAR=1,1`: the stock car, no power or grip factor; player GOLF with the parts the career has paid for at that point; fixed seed; traffic on; no resets), master `4712d02`:

| Event | Track | Autopilot time | Limit easy / medium / hard |
|---|---|---|---|
| 7 | 1102 r | 93.1 | 115 / 105 / 95 |
| 15 | 1104 | 145.6 | 172 / 162 / 152 |
| 26 | 1105 | 134.4 | 170 / 156 / 144 |
| 47 | 1103 r | 121.8 (117.0 in the 2nd way of driving) | 138 / 128 / 120 |
| 68 | 1106 | 115.1 | 147 / 137 / 127 |
| 77 | 1107 r | 134.0 | 159 / 147 / 136 |
| 97 | 1109 | 107.2 | 137 / 126 / 117 |

- Easy and medium: every event is won on the first way of driving. Hard: all but event 47, which misses by 1.8 s on the first way and is won with 117.0 s on the second. With the seeds 1, 2 and 3 added to the race seed it wins on the 1st, 5th and 5th way (118.5, 116.9, 117.7 s): **event 47 on hard is the tight one**, the others have 2 to 12 s to spare (event 7: 1.9 s).
- With the over-car (power x3, grip x2.2, `-overcar 3,2.2`, what full runs used until NFS-6534) hard is won with 17 to 41 s to spare on 47, 68, 77 and 97 (91.3, 82.6, 96.7, 79.1 s).
- What it shows: a sequence of key presses that wins exists with the stock car and our physics. It does not show that a human can do it; the autopilot looks ahead with copies of its car and touches walls 11 to 73 times per run. On event 7 and on 47 (hard) it has under 2 s to spare.
- The original's own times are still not measured (Speed.exe is under copy protection here, the test machine was not free). So whether our physics is slower than the original stays open; the evidence is only that no limit is out of reach.

### Regeln des Originals

| Punkt | Verhalten | Beleg |
|---|---|---|
| Limit | `+0x1c[Schwierigkeit]` in Sekunden, gelesen mit der globalen Schwierigkeit | V 0x4b5f59, 0x4b5fe9, 0x6cc9fc = 4000 |
| Zeit | Gesamtzeit ab GO. Sprintstrecken haben eine Runde, die Startlinie setzt die Uhr nicht zurück | V 0x434270, 0x4338c0 |
| Sieg | Zeit echt kleiner als das Limit | V 0x5a2f10 |
| Display | The lap clock (`CurrentLapTime`) shows the time left: lap start - clock + limit, with zeros (flag 4). Only in race condition 2 (`[0x78a30c]`), with a limit (`[0x78a310]`) and `[0x78a368]` = 0. Implemented in `HudModel::update_laps` | V 0x4a1820, 0x4a1932..0x4a19ac |
| Lap total | Shown as in a circuit (`1/ 1`); only race condition 1 on an open route hides it | V 0x4a1874, footage of event 7 |
| At zero | Nothing ends. The clock shows `0:00.00`, then goes on with a minus sign (`-0:05.00`), and the race runs to the finish line, where the time decides. The race update 0x435570 compares the limit only for a racer who has just completed a lap | V 0x586580 (0x5865fe), 0x4358fb..0x435953 |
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
- Junkman parts (level 4): the game gives one per event ([../frontend/reward-screens.md](../frontend/reward-screens.md)). The calculation counts all rewards of the events won before, so it is the upper limit.
- Der Prüffahrer reagiert auf kleinste Rechenunterschiede (Strahlsuche), seine Zeiten schwanken zwischen zwei Physikständen um bis zu 15 %. Für den Vergleich zählt die Rechnung.

### Wo die Physik zu langsam sein kann

Da ein Mensch im Original die schweren Limits trotz Verkehr schaffen soll (Annahme), fehlt uns vermutlich Tempo. Karte 3474 hat PhysicsMover 0x4774a0 und alles Gerufene auf Anweisungsebene mit der Engine verglichen (Liste und Adressen in `module-dynamics.md`). Gefunden und behoben: der Faktor 1.05 gilt bei keinem Auto (CarTypeInfo+0xd8 = 0), die Ruhedämpfung ist unter Gas aus (0x477729), Längskraftprojektion am gelenkten Rad (0x478570), Achsaufteilung beim Startimpuls (0x46e020), Rückschaltgrenze (0x46e5b0), Nitro-Moment aus 0x6fff34, Halten vor dem Start über den Impuls (0x477e09) und die Drift-Kupplung (0x461773). **Keine dieser Abweichungen macht das Auto schneller.** Anfahren etwas langsamer (SKYLINE mit Teilen 3,72 statt 3,57 s auf 60 mph), Kurvengriff und Bremsen praktisch gleich, die Rechnung für Event 7 von 110,5 auf 111,4 s. Seit Karte 3524 gelten auch die Beläge 12 bis 28 aus 0x6ef2f0; davor griff die Engine dort eher zu fest als zu schwach.

Der Antritt bleibt hinter dem geloggten Lauf aus Caliko06 `docs/re/accel.md` (nach 1 s 7,6 gegen 9,9 m/s). Die Kette Rad- und Motordrehträgheit, Kupplung, Haftzweig stimmt mit dem Code überein und kostet im 1. Gang rund 28 % des Radmoments; das Modell in accel.md, das den Lauf trifft, rechnet ohne Drehträgheit. Der Lauf ist kein Beleg für das ausgelieferte Spiel: accel.md Abschnitt 6 nennt den Referenzlauf des ausgelieferten Spiels (unter Wine) als ausstehend, und laut `feel_patch_plan.md` läuft der "Original mode" des Browser-Ports mit denselben Patches und ist nicht das ausgelieferte Spiel. Damit gibt es für keine der drei Größen (Antritt, Kurvengriff, Bremsen) eine belastbare Messung des Originals; Kurvengriff und Bremsen zählen in der Rechnung am meisten. Nicht noch einmal geprüft: Lenkgrenze und Lenkgeschwindigkeit (0x460a80, 0x460de0) und die Reihenfolge in 0x46abd0. Auf 1109 (rund 2200 m) wirft die Landung auf einer Rampe das Auto außerdem mit bis zu 17,6 m/s nach oben (ungeprüft, ob das Original das auch tut).

Tests of the limit and its display: `hud_time_trial_limit`, `race_time_trial_limits` (all seven events, three difficulties).

Test: `race_time_trials` (Standard Event 7; `NFSU_TEST_TIME_TRIALS=all` fährt alle sieben und gibt die Tabelle aus, rund 6 Minuten).
