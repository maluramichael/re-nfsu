# Modul dynamics: Fahrphysik nach dem PhysicsMover von Speed.exe

Runde 2. Ersetzt die eigenen Modelle aus `docs/module-vehicle.md` (quasistatische Lastverlagerung, Radträgheit, Automatik, Kupplung) durch die Logik des Originals. Quelle ist das Ghidra-Dekompilat im Caliko06-Klon (`census/ghidra/decomp_*.c`), wo es fehlte die Disassemblierung des Abbilds (Speicherabbild der eigenen Installation, Datei-Offset = Adresse − 0x400000), Konstanten und Tabellen aus demselben Abbild. Caliko06s Patches (`carsmooth.c`, `patches_*.py`) sind nicht benutzt.

**Belegt** heißt: im Dekompilat oder in der Disassemblierung gelesen, Adresse genannt. **Vermutet** heißt: der Code gibt es nicht her, eigene Entscheidung.

## Aufbau wie im Original

Konstruktor 0x476840 baut eine Liste von Bauteilen; `Vehicle` hält sie als Strukturen:

| Original | Nachbau | Zustand (integriert) |
|---|---|---|
| RigidBody 0x584800 (body+0x20 Position, +0x30 Achsen, +0x70 Impuls, +0x80 Drehimpuls, +0x90 Ruhe) | `Body` | Position, Achsen, Impuls, Drehimpuls, Ruhemaß |
| Wheel 0x5868e0 (+0x24 Winkel, +0x28 Drehzahl) | `Wheel` (Radteil) | Drehwinkel, Drehzahl |
| Suspension 0x5883e0 (+0x1c Einfederung, +0x20 Rate) | `Wheel` (Federteil) | keiner: Ableitung 0x588a90 liefert 0, Einfederung kommt aus der Bodenabfrage |
| Engine 0x46c7c0 (+0x14) | `Engine` | Motordrehzahl |
| DriveTrain 0x46d390 (+0x14) | `DriveTrain` | Kupplung |

Je Bild (0x4774a0): Pedale (RealDriver 0x461a60), Lenkung (0x460970), Pedale bereinigen, Getriebe 0x46e5b0, Masse und Vorspannung 0x477100, Bremse/Handbremse/Griff je Rad, dann `n = int(dt / 0.0044) + 1` Teilschritte (0x6ffe14). Je Teilschritt (0x46aa40):

1. Ableitungen in Listenreihenfolge: Körper 0x585410, Rad 0x587170 (mit Glättung +0x114), Motor 0x46cf80, Antriebsstrang 0x46dfa0.
2. Euler-Schritt auf alle Zustände.
3. Nachrechnen 0x46abd0: Körper 0x585810 (v = P/m, omega über die Inverse der Trägheit, Kräfte löschen, Schwerkraft), je Rad 0x586da0 und Feder 0x588580, Motor 0x46ca90, Antriebsstrang 0x46db60; Anschlagstoß 0x477300/0x588ab0.
4. PostStep 0x4783c0: Luftkräfte 0x462f90, Radlast 0x586f10, Reifenrechnung 0x478570, Reifenkräfte am Aufstandspunkt an den Körper (0x584cd0), Luftdrehdämpfung 0x4791f0.
5. The axes of the body are made square again (`0x40bd40`), after all of the above.

Wanken, Nicken und Einfedern entstehen daraus: die Federn tragen den Körper an vier Punkten, die Reifenkräfte greifen am Aufstandspunkt an. Es gibt keine Lastverlagerungsformel und keine Schwerpunkthöhe als Parameter mehr.

## Was exakt wie im Original ist

| Teil | Adresse | Inhalt |
|---|---|---|
| Körper-Ableitung | 0x585410, 0x585360 | dAchse = omega × Achse; Drehdämpfung Tabelle 0x704478 über abs(omega); Ruhemaß +0.1/s bzw. −10/s gegen Tabelle 0x70448c über max(v/4, omega/2); Ruhedämpfung Impuls·8·Ruhe, Drehimpuls·2·Ruhe; Giermoment auf ±phys+0x288 (17) geklemmt |
| Körper nachrechnen | 0x585810, 0x584b10 | v ≤ 200, omega ≤ 250; Inverse der Trägheit phys+0x120, mit Bodenkontakt die zweite Inverse mit Izz·phys+0x160 (2.0 beim RX7); Schwerkraft 9.8 (0x7000ac) |
| Kraft und Stoß | 0x584cd0, 0x584e30 | je Beitrag Kraft ≤ 1200, Moment ≤ 100; Stoß ≤ 1000, Drehstoß ≤ 10 |
| Federbein | 0x588580, 0x587070 | Abstand zur Fahrbahnebene entlang der Hochachse, Einfederung x = t + r, geklemmt auf phys+0x184/+0x188 (vorn) bzw. +0x1a4/+0x1a8; Kraft (max(x,0)·k0 + 1)·k1·x + Dämpfer (Einfedern [+8], Ausfedern [+0xc]) + Vorspannung + Stabilisator·(x − x Partner), nie negativ |
| Vorspannung, Abtrieb | 0x477100, 0x588520 | Gewicht 9.8·m plus (phys+0x264 + phys+0x268)·v_vorwärts·phys+0x26c, nach Radstand und Schwerpunkt phys+0x0 geteilt; Anlenkpunkt = Radposition − Schwerpunkt |
| Drag and downforce | 0x462f90 | s = v / car+0x404. Drag phys+0x260·s·v against the velocity, twice that with the throttle closed and then 0.1 m below the centre of gravity. Downforce phys+0x264·s·cos⁴ one metre in front of and phys+0x268·s·cos⁴ one metre behind the centre of gravity, along the car's down axis; in the air the sum is split 0.4 / 0.41 and scaled with up.z |
| Slipstream | 0x426450, 0x426300 | `physics/slipstream`: takes car+0x47c (at most 0.9) off the drag, the downforce stays. Sum over all other cars, traffic too, that drive at least 1 m/s and are at most 60 m away. Wake length = table over the speed of the car in front (10 m at 5 m/s, 60 m at 150 m/s) times (cos − 0.95) / 0.05, cos between its direction of travel and the line to it; share = table over distance / wake length (1, 0.9, 0.75, 0.55, 0.3, 0). `slipstream_original` compares 20 positions with 0x426450 run in a CPU emulator. `RaceSimulation` takes the state before the step for all cars; the original moves the opponents before the player, who so sees them one step further. Traffic that was not hit drives without physics here and gets no slipstream itself |
| Ackermann | 0x588240 | inneres Rad voller Winkel a, äußeres L·a / (a·T + L) |
| Radlast | 0x586f10 | Last = max(0.3, 4·((lat × n) × lat)·n − 3) · Federkraft |
| Reifen | 0x587330, 0x587220, 0x587740, 0x587830 | Brems- und Handbremsmoment (·4, ·10), Blockiertest (·1.2, 0.1·abs(omega)), Gleiten ab 0.5 m/s Längsschlupf, Seitenkraft aus 7 Tabellen, Reibkreis mit Antrieb ·1.5, Rückschub Fx −= 0.5·sin(alpha)·Fy ab 1 m/s, Bremsmoment ·0.15 bei Rückwärtsschlupf ohne Handbremse |
| Raddrehung | 0x587170, 0x586da0 | geglättetes Moment, Rollwiderstand 0.002·omega, im Haftzweig −Schlupf/(r·dt); keine Vorzeichenumkehr der Drehzahl innerhalb eines Teilschritts (+0x110) |
| Längskräfte | 0x478570 | 5 Durchgänge: Fx je haftendem Rad so, dass Radbeschleunigung und Bodenbewegung (inkl. Gieren) zusammenpassen, dazwischen 0x46e360. Die Bodenbeschleunigung projiziert das Original mit wheel+0xb0 und +0xc0, also mit den x-Komponenten von Längs- und Querachse: am gelenkten Rad ax·cos − ay·sin (`contact_long_accel`) |
| Motor | 0x46cff0, 0x46ca90 | Kurve (+ Turbo) mal Engine+0xa0 (car+0x404), mal 1.05 (0x700024) nur mit Engine+0x74; den Wert schreibt nur 0x476c30 aus CarTypeInfo+0xd8, der bei allen 35 Autos 0 ist (Datei und Speicherabbild). Gas·Faktor +0x80, Motorbremse −(1 − Gas)·Kurve, Begrenzer ab max − 50 für 0x700004[Gang] s, dabei Motorbremse ·4, im Leerlauf negativ ·0.85 |
| Nitro-Moment | 0x46cff0, 0x46c7c0 | Zuschlag aus der Tabelle Engine+0x60: 9 Punkte von Leerlauf bis Schaltdrehzahl über 0x6fff34 (0.3, 0.4, 0.45, 0.5, 0.55, 0.6, 0.7, 1.0, 0.7), mal phys+0x2ac, unabhängig vom Gas |
| Kupplung und Strang | 0x46dfa0, 0x46db60, 0x46e270, 0x46e360, 0x46e440, 0x46e020, 0x46d680, 0x46d830, 0x46d8b0, 0x46d9f0, 0x46e540, 0x46e580 | Zustände 0 öffnet (−3·Rate), 1 offen, 2 schließt (1.5·Rate, Gas ·0.7), 3 geschlossen; Kupplungsmoment 0.04·c·Δomega (Δ ≤ 300, ·0.3 bei Vorzeichenwechsel über 2000 U/min); Achsaufteilung mit Sperre 0.35, beim Startimpuls mit 1 bzw. 2 Takten (CarState+0x3c8) fest 1 − p bzw. p (`axle_share`); Motorzug bei geschlossener Kupplung; Schubbegrenzung Tabelle 0x705ea0 |
| Schaltpunkte | 0x46d1c0, 0x46d760 | Suche ab (idle + redline)/2 in 50er-Schritten, Zufallsversatz [−100, 0] je Schaltung (Xorshift wie 0x46d760) |
| Automatik | 0x46e5b0, 0x46d700 | hoch ab Schaltdrehzahl, wenn alle vier Räder aufliegen und Schlupf < 4; runter unter Drehzahl nach dem Hochschalten (+Versatz) und unter (i/i−1)·min(Schaltpunkt(g−1) − 100, Schaltdrehzahl) − 200: für den Gang darunter ruft 0x46e5b0 0x46d700 mit cl = 1, dann gilt die feste Untergrenze +0xc8 (0x6fff30) statt des Zufallsversatzes |
| Kupplung im Drift | 0x461773..0x4617c0, 0x46db60 | DriveTrain+0x74 = Handbremse > 0.6 (Driftmodus oder Driftrennen, kein Drag). Mit +0x74 springt jeder Zustand nach 1 (offen), das Gas zählt voll (Engine+0x80 = 1), aus Zustand 1 geht es erst nach dem Loslassen weiter |
| Ruhedämpfung im Rennen | 0x477729 | body+0x130 aus, sobald Gas > 0.3 (0x6cc7b4) ist, oder wenn alle vier Räder aufliegen und \|vorn.z\| > 0.15 (0x6b711c) |
| Halten vor dem Start | 0x477e09..0x477f1b | Spielzustand 2 und 3: nach jedem Teilschritt Impuls body+0x70 = 0, solange +0x68 gesetzt ist. Gas bis 0.5 hält und setzt +0x69; Gas über 0.5 gibt, wenn +0x69 und +0x6c es zulassen, für 0.4..0.55 s frei (0x6b7114, 0x6b7118), höchstens zweimal (+0x6c = 2, Konstruktor 0x476f59). Motor, Kupplung und Räder laufen frei (`Vehicle::set_pre_race`). The releases move nothing because the start line keeps every car in neutral with full brake (`Vehicle::set_start_line`, `module-drag.md` 2.3) |
| Pedale | 0x461a60, 0x4615b0 | Rückwärts unter 0.5 m/s: Bremse·2 wird Gas, Gang R; zurück auf Automatik, sobald Gas überwiegt |
| Griff | 0x4774a0, 0x4773f0 | Grundgriff 0.85; Hinterachshilfe kumulativ über Rad 2 und 3 (Datenrad 3 bekommt den Faktor doppelt); Handbremse hinten (0x6ffe28), über 0.2 plus 0.5; Rampe this+0x7c |
| Startimpuls | 0x479640, 0x454f30 (Tabelle 0x705e44) | unter 15 mph startet der größte Längsschlupf m = min(s, Last/3·s) über 0.5 m/s Takte: Faktor = Tabelle(m) / Spalte [19 + Klasse] der Antriebsartzeile, Zahl = ftol((1.5 − Tabelle)·6 + (Rad & 1)), Takt 0.5 s, zählt nur bei 2.5 m/s Schlupf herunter, Schluss nach 1 s ohne Durchdrehen oder ab 0.3 rad Schräglauf. Gerade Zahl: Räder 1 und 2, ungerade: 0 und 3 (Datenreihenfolge, also je eine Seite; Caliko06 nennt die Räder FL, FR, RL, RR ohne Beleg, dann wären es Diagonalen) |
| Leistungsklasse | 0x57f2b0, 0x581b30 | Beschleunigungstabelle in 3-mph-Schritten (ein Gangwechsel je Schritt, letzter Wert genullt), auf 64 Punkte über 0..98.3 m/s umgetastet, Integral über (a − k·v²/m) bis der Widerstand gewinnt, Schwellen 0x6b5bd8 {0, 280, 390, 500} → Klasse 3..0, Verkehrsautos 3. Serie: RX7 und SKYLINE 2, sonst 3 |
| Lenkung | 0x460970, 0x460a80, 0x460de0 | Grenzwinkel aus Tabellen 0x705f48/0x705f84/0x705f70, Pedale; Gegenlenken nach Schwimmwinkel (Tabelle 0x705f20, im Drift 0x705f34 über IsDriftModeActive 0x4607a0; Schalter 7°/5°, 30/40 mph); Ziel = Grenze·Eingabe·phys+0x270, nur nach oben bei 45° gekappt; Lenkgeschwindigkeit 110·Tabellen 0x705f98/0x705f84/0x705fac; unter 1° null; als short gespeichert |
| Steering history | 0x584500 | Input averaged over the last 0.55 s (at most 33 frames) for limit and rate, rate table averaged over 0.15 s (at most 9); while |average| >= 0.5 and not counter steering the limit does not drop (0x460d74). `physics/steering`, test `steering_like_original` against the emulated routine |
| Kollisionsstempel | 0x460a80, 0x705fe0 | [[car+0x3c]+0x14c] skaliert die Lenkgrenze 1 s lang gegen 0.7 der theoretischen Höchstgeschwindigkeit; Faktor ist die exakte abschnittsweise lineare Tabelle 0x705fe0 (Daten 0x705fc0): (0,0.2), (0.2,0.5), (0.5,0.7), (0.7,1), danach 1; Gegenlenken mit 0x6ccc98. Only the human driver (0x460930 has one caller, 0x4616a0; `Vehicle::set_human_driver`). Walls and cars stamp (0x467360: polygon flag 2 and body types 0..2). Tests `steering_collision_stamp`, `dynamics_collision_stamp_human` |
| Reset-Zustand | 0x42a530, 0x465d00 | car+0x38: 0 normal, 1 Aufprall (Stoß >= 30, 0x6b72bc), 2 aktiver Kollisionskontakt ([car+0x3c]+0x1c > 0); 1 und 2 enden erst bei 4 Rädern am Boden und ohne Kontakt, 1 zusätzlich nach 0.1 s (0x6b7c00). Zustand 1 schaltet body+0x130/+0x134/+0x138 und Aero ab; Luftdrehdämpfung 0x4791f0 ist in 1/2 aus; bei Zustand 1 ist der Drehstoßfaktor 1.0 statt 0.4 (0x46a260/0x6b7280). The impact state is set before the impulse (0x46c3ee before 0x46c5d2), so the crashing hit turns with 1.0. Tests `dynamics_reset_state`, `dynamics_crash_turns_more` |
| Road noise | 0x5870e8, 0x441d80, 0x6ef2d0 +0x18/+0x1c, 0x7009d8 | `surface_noise(surface, x, y)` is added to the ground height under each wheel (`physics/surface_table`, shared with the camera). Test `dynamics_road_noise` |
| Driving aids | 0x42a860, 0x479c30 | After the substeps in PostStep. 0x42a860 (rotation damping and a torque towards the direction of travel) takes an angle from the driver that is always 0, so it never acts and is not rebuilt (see below). 0x479c30 (front wheel drive, not in drift, both front wheels driving, below 44.7 m/s): pitch torque -1.75 times cg height times front force. `physics/assists`, test `front_drive_torque_like_original` |

## The second physics class: MellowMover

The original has two vehicle physics. The rest of this document describes the full one (`PhysMov`, constructor 0x476840, car+0x28 = 1). The other is a cheaper one that the program calls `MellowMover` (constructor 0x4740d0, car+0x28 = 3, frame 0x474a90, PostStep 0x474d10). Read in the machine code of `Speed.exe` 1.4 (NFS-6409, NFS-6448), rebuilt in `physics/vehicle_mellow.cpp` and `game/mover_choice.h`.

**Who drives with it** (0x425150)

- The player, and everybody in a drag race: full physics. Opponents: MellowMover.
- Until the start and for 5 s after it, opponents have the full physics: their time is set again in every frame of the countdown (0x44b372).
- A car the player hits, opponent or traffic, gets the full physics for 5 s (0x44c860, 0x6b7708). When the time is over and not all four wheels are down, it gets one more second (0x44b3bb).
- A car that has finished or is out of the race goes back to the full physics (0x44b378).
- Traffic that is hit by anybody else gets the MellowMover (0x46a002).
- Place, speed, wheel speeds, gear and engine speed go over (0x426110), the springs start anew and compute twice, so there is no jerk (0x474640, 0x4782c0).

**How it computes**

- Substeps of at most 0.0084 s (0x6fff10) instead of 0.0044 s. Body and aerodynamics (0x462f90) are the ones of the full physics. The rest is one part (0x475070).
- **Wheel loads** 0x475460: weight and downforce, shared by the place of the axles. After an impact (car+0x38 = 1) with 12.25 instead of 9.8 m/s2.
- **Springs** 0x475a00: spring, damper and anti-roll bar as in the full physics, but straight below the car and without road noise.
- **Engine and gearbox** 0x4757d0: no clutch. The engine turns with the driven wheels, between idle and maximum speed. Gears change at once, several in one step if need be, at the shift points of the full physics without their random part.
- **Wheels** 0x475530: drive torque times final drive, gear and share of the axle, brake torque, and the tyre force with a lever that grows with the speed (0.05 at a stand, 0.5 from 20 m/s, 0x705e78), all by an inertia of 0.008. A brake above 0.95 locks a wheel that turns slower than 30 rad/s, below 0.2 it is free again. The handbrake counts as half a brake on all four wheels.
- **Tyres** 0x475d00: force = 1.25 times load times slip in m/s, along and across the wheel alike, up to four times the load. Above a slip of 0.05 m/s it is multiplied by the friction of the car, 0.25 to 0.5 by its rating (0x474203). There is no slip angle curve and no loss of grip in a slide.
- **Rubber band** (car+0x404): above 1 it counts 3 times on the drive and 2.5 times on the tyre force.
- **0x474dd0** damps the rotation with fewer than two wheels down: torque = -omega times mass times table 0x705e98 (0 up to 0.1 rad/s, 20 from 2 rad/s), not in reset state 1. Its two torques for a car in the air are zero apart from rounding. The full physics has 0x4791f0 instead.

**Compared with the original:** the original routines, run in an emulator with the same inputs, and the engine end less than 0.5 m apart after 10 s (standing start, braking to a stop and into reverse uphill, corners with rubber band, a 2.5 m drop; `mellow_mover_like_the_original`). One known difference: after a switch the original computes the downforce of the very first substep as if no wheel were on the ground.

**What it changes**, stock cars on a flat road, full physics / MellowMover:

| Car | 0-60 mph | 0-100 mph | speed after 60 s | braking from 40 m/s | cornering at 30 m/s |
|---|---|---|---|---|---|
| Civic | 8.8 / 9.0 s | 21.9 / 25.6 s | 61 / 54 m/s | 56 / 18 m | 22 / 42 m/s2 |
| RX7 | 4.9 / 4.9 s | 11.0 / 12.0 s | 76 / 72 m/s | 57 / 19 m | 23 / 48 m/s2 |
| Skyline | 4.6 / 2.6 s | 10.3 / 6.1 s | 84 / 109 m/s | 52 / 15 m | 22 / 49 m/s2 |

The race times of the opponents hardly changed with it (mean of 32 races with three opponents each: 169.8 s before, 168.7 s after), because the AI driver still planned with its own limits for corners and brakes. The next section replaces them.

## Corner and brake limits of the opponents

Read in the machine code of `Speed.exe` 1.4 (NFS-6975), rebuilt in `game/opponent_pace.h`. **The original has no such limits.** An opponent works out neither the curvature ahead nor a braking distance. The files of the track say how fast to drive, and the brake follows a simple controller.

**Target speed** (0x44c550)

- Every node of the road network (chunk 0x34121) has a speed in m/s for each of its five racing lines and both directions (node +0x6a, one byte). A corner has low values, and the nodes before it already go down. A byte of 0 counts as 30 m/s (0x6ccac0).
- The performance class of the car picks the line (0x44baf0), 0 is the fastest.
- Target = speed of the node, times the speed factor of the skill (table RacerAITuning in GLOBALB, record +0x14: 0.95 for skill 0, 1 from skill 5), times the raw value of the rubber band (ctx+0x4b8). Unlike the engine, which only ever gets more power, the target also goes down when the opponent leads.
- The node is not always the closest one (0x44cf30). Every 5 s (table [520]) the driver draws a shift from -(b + 1) to b nodes, with b from the skill (record +0x50: 8 for skill 0, 4 from skill 5). So a weak driver brakes too early or too late more often. The ends of a road section hold the shift.
- The strategy of a racer may set a limit on top. The one of an ordinary race sets none (0x6cc98c = 1e9).

**Pedals** (0x45fc90)

- The difference between target and speed goes through a PID controller: 0.1 for the difference, 0.02 for its mean and 0.02 for its slope, both over the last four frames. The result is added to the pedal of the frame before, throttle above 0 and brake below. The step per frame is limited, 1 at a stand down to 0.2 from about 53 m/s (0x70617c).
- The brake is only used from 2 m/s too much on (0x6b74a8). Below that the car rolls.
- With a target below 5 m/s there are only full pedals or none, with one below 2 m/s it stops.
- Once the race is 10 s old (0x6cca94), slipping tyres take a part of the pedal away (0x460100, 0x45e7b0). The slip is the speed of the rim minus the speed of the car, added up over the wheels with more than 4 m/s. A second controller over four frames gives the most the pedal may be pressed: 1 minus 0.2 for the slip, 0.02 for its mean and 0.005 for its slope on the throttle, and 0.02, 0.02 and 0.005 for locked wheels on the brake. The next frame goes on from the shortened pedal.

**In the engine**

- Opponents in street races drive by this. The player's car with `-autodrive` and the autopilot keep the limits of `AiDriver` and their own planning.
- Some actions set a target of their own instead ("Actions of the opponents"). The racing lines are in the next section.
- Own rules: only nodes less than 100 m along the route from the car count, and the limits because of traffic stay.
- Guesses: the first shift is drawn at the start of the race. The original also leaves the cut by slip out for one type of car (3) and for a flag of the racer that we take for "has finished"; neither is rebuilt.

Measured before and after NFS-6975, all 32 circuit and sprint races, one player car with `-autodrive` against three opponents (seconds are the mean time of the opponents, resets are added up over 96 cars):

| Field | Time before | after | Resets before | after |
|---|---|---|---|---|
| RX7 against FOCUS, CIVIC, ECLIPSE | 157.4 s | 137.9 s | 15 | 10 |
| all stock GOLF | 179.7 s | 159.8 s | 20 | 11 |
| all stock MIATA | 174.1 s | 155.0 s | 20 | 11 |

Tests: `opponent_pace_speed_of_node`, `opponent_pace_skill_and_rubber_band`, `opponent_pace_pedals`, `opponent_pace_slip_cuts_the_pedal`, `opponent_pace_in_a_race`.

## Racing lines of the opponents

Read in the machine code of `Speed.exe` 1.4 (NFS-6979), rebuilt in `game/road_walk.h`, `game/opponent_path.h` and `game/opponent_steering.h`. An opponent does not look for a line. The files of the track hold five of them, and the driver steers at a point some way ahead on its own.

**Which way** (0x44cf30, 0x5a53c0, 0x458bd0)

- The performance class of the car picks the line, as for the speed above.
- The driver keeps its node and walks from node to node: at least 10 nodes, and as far as the car gets in 2 s, but at least 50 m. It looks for the closest node anew when the car is beside the road by more than half its width and another road is closer.
- At a branch of the road the kind in the link decides (0x462840):

| Kind | Taken |
|---|---|
| 0, short cut | by the chance of the skill (table RacerAITuning, record +4): from 0 for skill 0 to 0.9 for skill 9 |
| 1, detour | by the chance in record +0, which is 0 for every skill |
| 2, the way goes on here | always |
| 3 | the road ends |
| 4 | half of the time |
| 5, 7 | never |

- Kinds 0, 1 and 4 are never taken in the first 12 s of the race (0x700a9c). A decision is drawn once and remembered until eight others came.
- Kinds 8 (other types of car) and 9 (crossing of the train, 0x454a20) do not occur on the 16 race tracks.

**The points** (0x45ae10, 0x45c370, 0x45c640)

- Every node gives one point: node, plus the offset of the line, plus what is left of the old line after a branch, plus the offset of the car's own way.
- After a branch the new line starts where the old one was and comes to its own place by 0.04 m per metre (0x5a5f80, 0x6b592c).
- A new path starts beside the line where the car is, or on the line if the car is less than 2 m away (0x6b74e4). From node to node it comes 1 m closer to the line (0x700638).
- That own offset stops half a car before the edge of the road. Above 26.8 m/s there is 0.25 m more room, above 29.5 m/s 0.5 m, not in the first 5 s (0x45c550).
- Points the car has passed are dropped (0x459710).
- A new point is left out when it is less than 1 m from the last one, or less than 20 m and backwards from it (0x4594d0, 0x6b7518, 0x6b751c). That happens at a branch, where the new road may start beside or behind the old one.

**Steering** (0x45fb30, 0x45e970)

- The driver steers on its own copy of the path. It has the same number of points, set at equal distances along the old line (0x459980, called by 0x45faf0). So its chords cut where the nodes are uneven. Fewer than three points stay as they are.
- The driver aims at a point on the path, measured from the car: 7.2 m ahead at a stand, 22.5 m at 53 m/s and 50.3 m at 160 m/s (0x70049c, times 0.9).
- There are two errors: the angle from the direction the car points in, and the one from the direction it moves in. The second one counts from 10 m/s on, fully from 20 m/s (0x7060c0). The first has a share of 0.3 as long as the two are less than 10 degrees apart, and all of it from 30 degrees on (0x7060a8). So a sliding car is steered by where it points.
- The error, its mean and its slope over five frames give the angle of the wheels. The gains depend on the speed (0x7003fc, 0x700424, 0x700474), the ones for the error and the slope also on the class (up to 1.2 and 2 times for class 3). At most 45 degrees.
- The angle changes by a limited step per frame, less at speed, and twice as fast back towards the middle (0x7005f8).
- The result is the angle of the wheels itself (0x4603d0). The limits for the player's steering do not apply.
- Right after a hard hit against a wall the angle is 100 times the error instead, so full lock towards the point (0x45f200 to 0x45f2af). It needs all of this: the full physics (car+0x28 = 1, so an opponent only in the 5 s after the player hit it), a front wheel on the ground, a track polygon with |normal z| below 0.1, a last impulse less than 0.2 s ago (0x6b7494) and more than 10 t m/s of impulses in that contact (0x6b7498). The impulses of a contact add up (0x465830) until none came for 0.3 s (0x420aa5).

**In the engine**

- Opponents in street races drive by this. The player's car with `-autodrive` and the autopilot keep their own line and steering, alone on the track they drive bit for bit as before.
- Where the road network gives no way on, the opponent uses the line of `AiDriver` again. A car that is reset is still put on that line.
- Own rule: evading traffic shifts the point ahead sideways. Passing, blocking and drafting shift the path, see the next section. The rule that takes the foot off the throttle at full lock does not apply on the road network.
- Own simplification: one sum of impulses for all walls of a car, the original has one for each polygon.
- Not rebuilt: with both front wheels in the air the original turns the wheels the way the car moves, at most 5 degrees (0x45f2b4).
- A byte in the link (+0xf, read at 0x4628b2) closes a branch. It is 0 in every link of the 16 race tracks and of the 14 drift and drag tracks, so our reader leaves it out (NFS-7020).

Measured before and after as above, on macOS. Only the three opponents count, so the numbers do not compare with the table above, which was measured in another way:

| Field | Time before | after | Resets before | after |
|---|---|---|---|---|
| RX7 against FOCUS, CIVIC, ECLIPSE | 138.0 s | 135.6 s | 12 | 3 |
| all stock GOLF | 138.9 s | 136.0 s | 9 | 1 |
| all stock MIATA | 140.1 s | 136.5 s | 15 | 6 |

Both sides were measured before the new landing of street props (NFS-6993). With it the opponents take 135.7, 135.6 and 136.3 s, with 3, 3 and 1 resets.

Tests: `opponent_path_points_of_the_line`, `opponent_path_over_a_branch`, `opponent_path_never_leads_back`, `opponent_branches_of_the_skill`, `opponent_steering_controller`, `opponent_path_in_a_race`, `opponent_path_points_are_even`, `opponent_wall_hit`.

## Actions of the opponents

Read in the machine code of `Speed.exe` 1.4 (NFS-7020, Avoid in NFS-7035, the reactions in NFS-7088, GetUnstuck in NFS-7149), rebuilt in `game/opponent_actions.h` with the ways past a car in `game/opponent_ways.h` and the reactions to crossing traffic, hits and accidents in `game/opponent_reactions.h`, backing out in `game/opponent_unstuck.h`. Caliko06's `docs/re/race_ai.md` describes Pass, Block and Draft, both readings agree. An opponent always does exactly one thing. In every frame the selector (0x44d8b0) asks for each action whether it wants to start, and a new one only replaces an action of a lower rank (0x44bc30).

| Action | Rank | Rebuilt |
|---|---|---|
| PickRouteToAvoidAnimation (0x454930) | 600 | no: the train, see below |
| GetUnstuck (0x451b00) | 500 | yes |
| Accident (0x452630) | 500 | yes |
| IJustGotHit (0x44ed70), AvoidCross (0x452b40) | 400 | yes |
| Avoid (0x44f8a0) | 300 | yes |
| Block (0x450ec0) | 200, class 2: 400 | yes |
| Pass (0x450730) | 200 | yes |
| Draft (0x450480) | 100 | yes |
| JustDrive (0x4501c0) | 0 | yes: the line as above, or the lane beside a car until the line is free |

All of them hand the path builder (0x45c370) an offset from the racing line. The path starts where the car is, or on the line if the car is less than 2 m away, and moves 1 m to the side from node to node.

**Pass** (0x450730, 0x450bb0, 0x4508f0)

- From 5 s after the start (0x6cc954). Of the cars ahead the farthest one that fits is taken.
- It fits when the gap is less than 3 s x (its speed minus the own speed + 1.5 s x the difference of the accelerations) (0x4569b0, 0x7006f0). The speeds have this sign in the original (0x57b109). So a faster car alone does not start a pass: it takes a better exit out of a corner, or a car ahead that brakes. A car that is simply slower is a matter of Avoid. It may be a racer, the player or traffic.
- The driver has to notice the car, as for Avoid (0x462740).
- The planner (0x45bae0) then has to find a way without a contact in the next 2 s (0x7006ec). It tries the way of now, the line (only if one of the two drives more than 20 m/s, 0x700674), the side the other car leaves open, and the other side. A way that asks for more than 30 m/s² sideways does not count (0x6b7530).
- If the car ahead is faster than 20 m/s, the pass only starts on the line or on the open side (0x450b40).
- The open side (0x45c0d0): both, if the cars are less than 2 m apart sideways and more than 5 m behind each other. Otherwise the side the driver is already on. It changes when there is less than both half widths + 5 m to the edge.
- The way beside a car (0x45c760, 0x45cea0) keeps 2 m of room, 1.5 m to the player, 5 m to a car slower than 5 m/s. The distance the two already have sideways comes on top when it is larger (0x45cea0). It gets there two nodes before the other car and stays 1 m off the edge.
- The planner runs again in every frame. When it finds nothing, or when the other car is no longer ahead, the driver goes back to the line.
- It ends after 5 s (0x6b75ac), or after 3 s when the other car is more than 10 m behind, measured between the bumpers (0x6b7630, 0x6b762c). The start may renew it for another car.

- While the other car is ahead and the speeds differ by at most 5 m/s (0x6cc954), an opponent asks for nitrous in every frame (0x44f6c0). It fires when none is running and the waiting time of its skill is over (0x462b30, field +0x34). Four wheels on the ground and the second gear, which 0x44cac0 wants everywhere else, do not matter here.

**Avoid** (0x44f8a0, 0x44faf0, 0x44fb30)

- It is asked before all others and replaces everything up to rank 300 except itself. So class 2 does not stop blocking for it.
- It counts every car in the list of neighbours: racers, the player, traffic, also oncoming. The list (0x57a910) reaches as far as the car gets in 3 s, at least 50 m (0x462390).
- It starts when the way the driver follows now touches another car within 2 s (0x457590, 0x7006ec). Both cars are boxes on their ways, traffic counts 1.3 times as large (0x6b7554). The earliest contact is the threat.
- An opponent that backs at 2 m/s or more in GetUnstuck or Accident counts 1.3 times as large as well (0x6b7548, 0x4579a6 to 0x457add), and its way goes straight on along its movement (0x456ce0). The original does the same for the searching car itself; that has no effect, because neither action searches for contacts.
- It also starts while the driver is still in the lane beside a car that is not behind it yet, when (gap / difference of the speeds + 0.3 s) is at most 4 s (0x6cc7b4, 0x6b760c, 0x7006ec). The difference is the other speed minus the own one, so a slower car ahead gives a negative time and always counts. At the same speed the other car has to be closer than 10 m (0x6cca94).
- Then the driver has to notice it: a random number in every frame against field +0xc of the skill record (0x77a004). If it does not, that car is ignored for 1 s (0x462740, 0x6b734c).
- The planner (0x45b150) keeps the way of now if that is clear, then tries the line. After that it tries the left and the right of every car ahead, the farthest first. If both sides of an oncoming car are taken, it tries the open side with 4 m more room (0x6b74f8).
- The best way is the one with the highest average speed. The open side of a car counts 1.2 times (0x6b74bc), unless the edge of the road cuts it off. Between equal ones the later wins, so the side of the closest car. On such an open side the driver no longer looks at that car itself.
- When nothing is clear it takes the open side of the car it would hit, unless the way of now hits something later than that (0.1 s of tolerance, 0x6cc7b8).
- It plans again in every frame. In the first 12 s of the race it does that only when the player is the threat, for others it keeps its way and brakes (0x435ca0, 0x700a9c).
- Without a clear way it falls back when the threat is ahead and less than 1 m beside it, between the sides of both cars: 0.1 m/s slower than the threat (0x44e850, 0x6b7618). For traffic it never brakes below 20 m/s (0x6b7610).
- Up to 20 m/s of its own it squeezes along the closer edge of the road instead (0x45c640). Below 10 m/s it goes round a car slower than 5 m/s without braking.
- It ends after 3 s when it started with a clear way, otherwise after 2 s. The original hands the flag "clear" over as if it was a time (0x44f750). There is no early end.
- The lane beside the car outlasts the action. JustDrive goes back to the line after 3 s (0x6b7624), if the line is clear.

**Block** (0x450ec0, 0x451190, 0x451230)

- When it starts and which car counts: [race/karriere.md](race/karriere.md), "Aggression class". A car beside the road is not blocked.
- The goal is the lateral position of the car behind, measured from the own line. 1 m stays free to the edge (0x7061e8). The speed does not change.
- It is checked in every frame and ends with its reason.
- Table 0x77a330 holds a rank and a flag for each class. The flag lets the car move to the side and takes both half lengths into the gap. The file (chunk 0x34b00) sets it for all three classes.

**Draft** (0x450480)

- It gives no advantage, the driver falls back: when the nearest car ahead overlaps sideways and is less than 6 m away between the centres (0x6b7628), the wished speed is its speed minus (20 - gap) m/s (0x6b7620).
- The only ways into it are a pass whose car has left the race, and GetUnstuck without a road (0x44bbd0). It has no time limit and ends with any action of a higher rank. In our races it needs a Lap Knock Out.
- The slipstream has nothing to do with it, it belongs to the driving physics of every car.

**IJustGotHit** (0x44ed70, 0x452270, 0x4522a0)

- It starts when another racer touches the car, however lightly. Traffic does not count. The driver need not notice it.
- With several at once the player counts first. Otherwise a car ahead replaces one behind, and one with a smaller gap replaces one with a larger. The gap has its sign, so of two cars behind the farther one wins.
- It ends in the first frame without such a contact.
- The way leads into the lane beside the other car, on the side away from it (0x45ae10). Nothing checks whether that lane is free.
- The speed, always at least 20 m/s (0x6b76ac):

| Case | Speed |
|---|---|
| the other one is ahead, and the car is off the road within 1 s or already beside it and going out (0x44e9c0, 0x6b75f0) | what 0.2 s of full braking leave (0x44e950, 0x6b769c) |
| player ahead by more than both half lengths less 2.8 m (0x6b76a8) | 6 m/s slower than the player (0x6b76a0) |
| player side by side | speed of the road |
| opponent ahead | 0.1 m/s slower than it (0x6b76a4) |
| the other one behind | no limit (1000 m/s, 0x6cc844) |

- Full braking is the grip of the tyres on the weight and on half of the downforce (0x44e950).
- The lane outlasts the action, as with Avoid.

**AvoidCross** (0x452b40, 0x452bf0, 0x452d20)

- It starts when the first contact on the way of now, within 2 s, is a traffic car that came from a spawn point (chunk 0x34124). All other traffic is a matter of Avoid. The driver need not notice it.
- It remembers the side street, not only the car. It ends when the car has passed the middle node of that street by more than the wider half of the street and half its own length (0x5ab160, 0x5ab1b0). Until then it goes on, also without a contact, and takes over any new one.
- The planner (0x45d250) looks for a way without a contact for 2 s: the lane of now, or the line if the driver is beside a car, then the line, then lanes 4, 8, 12 m beside the line (0x6b7514) as far as the road goes. At each distance the side the crossing car comes from is first, so it passes behind it.
- With a clear way there is no limit on the speed.
- Without one it keeps its lane. If the gap to the other centre is at most 3 m when they meet (0x6b76c8), it wants to be through first: no limit, and nitrous (0x44f6c0). The original adds half of the own acceleration to the difference of the speeds, although that is the other speed minus the own one. So a car that accelerates is less likely to try.
- Otherwise it slows down to a share of its own speed by the time to the contact: 0 at 0 s, 0.9 at 0.67 s, 0.999 at 2 s, straight in between (0x6b76c4, 0x6b76cc, 0x6b76d0), at least 20 m/s (0x6b7610).
- At the end the lane goes back to the line at once (0x453060).

**Accident** (0x452630, 0x4526d0, 0x452710)

- It starts with fewer than two wheels on the ground and the car leaning by more than 45 degrees (0x6b76b0).
- The driver stops on the line. After 5 s (0x6b76b4) it asks to be put back on the road, by the same flag as a reset zone (0x427f53, 0x4314a0).
- It ends then, or when all four wheels are down and the car is upright.

**GetUnstuck** (0x451b00, 0x4519f0, 0x452070, 0x451dc0, 0x451f10)

- It is asked before all others and replaces everything up to rank 500 except itself, so also Accident. It needs a road under the path, 12 s of race (0x435ca0, 0x700a9c) and more than 6 s since its last start (0x462aa0, 0x6b7358).
- One of three reasons is enough:
  - The car is 20 m or more beyond the edge of the road (0x6b7690).
  - It is about to leave the road (0x44e9c0) at 25 m/s or less (0x6b7688), and the point it steers at is more than 60 degrees off the direction it moves in (0x4556d0, 0x6b75f4). About to leave means: off the road within 1 s (0x6b75f0), or already beside it and going further out. At 1 m/s or less the point 2 m ahead of the nose counts instead.
  - Something has been touching its front for 0.4 s (0x6b7680) while it drives 5 m/s or less (0x6b7684). It may be a wall, another car, traffic or a prop.
- The list of contacts (0x779be0) keeps the time of the first touch of each body and forgets it after 0.3 s without one (0x7000d8). A contact within 95 % of the width belongs to the front or the rear, one further out to the side (0x44ecd0, 0x6b75fc). Ahead is the direction of movement, or the heading below 1 m/s (0x464f20).
- The driver wants 15 m/s backwards (0x6b7674). The other value, 6 m/s (0x6b7678), is for every driver that is not an opponent, that is the traffic. In every frame it lays a new way from where the car is back to the racing line, 1 m to the side per node.
- The controller (0x45f790) changes direction like this: faster than 7 m/s the wrong way (0x6b7490 + 0x6ccc00) it brakes with 0.9 until 2 m/s are left. Then it takes the reverse gear and works the throttle as it does forwards, with both speeds taken as positive. While the car rolls backwards the wheels turn to the other side. After the action the same holds for the way back to driving forwards.
- It lasts at least 1.3 s (0x462ae0, 0x6b7350). It is 1.6 s (0x6b7354) for a car beside the road (0x44acb0) that has moved less than 0.2 m/s along the road (0x6b7340) on average over five samples 1.5 s apart (driver +0x4dc, 0x462430, 0x6b7344).
- After that it ends when nothing touches the front any more in the sense above, and the car points at the racing line at the next node, by 26 degrees or better (0x451dc0, 0x451cb0, 0x6b767c).
- It also ends then when something has been touching the rear for 0.4 s at 5 m/s or less, or when the car backs off the road and stands more than 70 degrees across it (0x451f10, 0x6b75f8). After 5 s it ends in any case (0x454c50, 0x6b75c0).
- At the end the steering and the pedals start afresh (0x452190, 0x45e650).

**The third value for the pedals** (action +0x1ec) has no effect. IJustGotHit, AvoidCross, Accident and GetUnstuck set it to 0 or 2, and 0x44c550 hands it to the controller with the wished speed (0x45e180), which keeps it at +0x208. After that only the code that saves and loads the state of the controller (0x45e205) touches it. No other instruction of the driver reads it, so there is nothing to rebuild. The second value goes to +0x204, a time that is only counted down (0x45f6f9).

**PickRouteToAvoidAnimation** (0x454930, update 0x454c90), not rebuilt

- It starts when a link on the path is closed by an animation, that is the train (link kind 9, 0x454a20). Such links do not occur on the 16 race tracks. Only the drag track 1201 has the train, and our drag drivers have a planner of their own.

**Other actions with a speed of their own**, not rebuilt:

| Update | What it does |
|---|---|
| 0x454490 | ObeyTrafficIntersections (vtable 0x6c92ac), only for traffic: gives way at a junction (0x5aaca0) |
| 0x4515c0 | PullOver (vtable 0x6c925c), about 15 m/s (0x6b7658) or braking. The selector of the opponents never asks for it |

**In the engine**

- Only opponents in street races act like this. The player's car with `-autodrive` and the autopilot do not: they evade traffic by the own rule in `AiDriver::avoid_obstacles`, as does an opponent without a road under its path.
- The ways are worked out along the road: distance ahead, and offset from the line. Another racer is taken to keep its distance from the line and its acceleration for 2 s, traffic its lane on the road, its speed and its speed across the road. The original uses their planned ways.
- Guess: beside any other car the way stays parallel for those 2 s. The original does that only beside the player and traffic (0x45cb00).
- Own rule: a car that is already further to the side than it needs stays there. In the original the way then moves out a little more in every frame, up to the edge of the road, and ours hit the wall where the road got narrower.
- Guess: traffic that counts 1.3 times as large grows in length and in width.
- The 30 m/s² are only compared with what the way adds to the bends of the line.
- A hit is a contact between two cars in the last step of the driving physics. A driver on its side for 5 s is put back like one that lost the road; the own rule for a car that makes no progress stays beside it.
- When the crossing car is gone but its street still lies ahead, the driver follows the line without a limit, as in the original.
- Crossing traffic is rare in our street races: with the highest traffic, in 4 of 288 races an opponent had to react to it.
- Own simplification: there is one timer for each end of the car instead of one for each body that touches it (`game/touch_timer.h`). A touch goes on when another body takes over.
- An opponent without a road under its path and the player's car with `-autodrive` keep the own rule for backing out in `AiDriver::back_out`.
- Not rebuilt: the bend ahead that picks the side when both cars are on the line and more than 50 m apart (0x5a6860).

Measured on macOS as above, 32 races each, only the three opponents count:

| Field | Time without actions | Pass, Block, Draft | with Avoid | with reactions | Resets without actions | Pass, Block, Draft | with Avoid | with reactions |
|---|---|---|---|---|---|---|---|---|
| RX7 against FOCUS, CIVIC, ECLIPSE | 135.7 s | 135.8 s | 135.7 s | 135.4 s | 2 | 0 | 2 | 2 |
| all stock GOLF | 136.0 s | 136.0 s | 136.0 s | 136.1 s | 5 | 1 | 0 | 0 |
| all stock MIATA | 136.3 s | 136.3 s | 136.0 s | 136.7 s | 2 | 2 | 0 | 5 |
| all stock CIVIC | 137.7 s | 137.6 s | 136.3 s | 135.8 s | 0 | 1 | 1 | 1 |
| all stock FOCUS | 136.2 s | 136.5 s | 136.1 s | 136.0 s | 0 | 1 | 0 | 1 |
| all stock ECLIPSE | 135.5 s | 135.2 s | 134.7 s | 134.8 s | 0 | 3 | 0 | 0 |
| all stock RX7 | 136.4 s | 136.2 s | 136.1 s | 135.8 s | 6 | 3 | 1 | 0 |
| all stock NEON | 135.8 s | 135.9 s | 135.6 s | 136.0 s | 2 | 0 | 0 | 1 |
| all stock SUPRA | 135.2 s | 135.6 s | 135.6 s | 135.6 s | 2 | 3 | 2 | 1 |
| together | | | | | 19 | 14 | 6 | 11 |

The races change with every detail, so a few resets more or less in one field are chance. The seed of the race alone moves the sum more than the reactions do:

| Sum of the nine fields | seed as above | 2 | 3 | 4 | 5 | together (1440 races) |
|---|---|---|---|---|---|---|
| with Avoid | 6 | 19 | 16 | 13 | 12 | 66 |
| with reactions | 11 | 15 | 17 | 14 | 13 | 70 |

With the highest traffic it is 27 resets both before and after the reactions. So they make no measurable difference to the number of resets.

Backing out by GetUnstuck, the same 1440 races (nine fields, seed as above, 2, 3, 4, 5), only the three opponents count:

| | seed as above | 2 | 3 | 4 | 5 | together | Races an opponent or the player's car does not finish |
|---|---|---|---|---|---|---|---|
| own rule for backing out, reset after 8 s | 11 | 15 | 17 | 14 | 13 | 70 | 0 |
| GetUnstuck, no reset after 8 s for the opponents | 10 | 15 | 18 | 16 | 7 | 66 | 0 |

- The mean times are the same within 0.2 s per field. The difference of the resets is chance.
- An opponent hangs for longer than 8 s now and then: a car that hits a wall right after the start may only back out after 12 s of race, and then not again for 6 s. The own reset after 8 s of standing (`RaceSimulation::kStuckReset`) cut into that, and without it nothing got worse. So it holds only for the other cars of the computer: the player's car with `-autodrive`, drag, and an opponent without a road under its path.
- The own reset after 15 s without progress on the route (`kNoProgressTime`) stays for all. With neither of the two, 28 of 864 races (seeds as above, 2, 3) were not finished, 26 of them because of the player's car and 2 because of an opponent.
- The points that lead backwards at a branch (0x4594d0, "The points" above) matter here. As long as they were kept, the point ahead lay behind the car for a moment, and GetUnstuck started in the middle of the drive.

Tests: `tests/test_opponent_actions.cpp`, `tests/test_opponent_reactions.cpp`, `tests/test_opponent_unstuck.cpp`.

Neue Felder in `CarInfo`: `cg_offset` (phys+0x0), `inertia_matrix` (phys+0x120), `ground_yaw_inertia` (phys+0x160), `suspension[2]` (phys+0x170/+0x190), `transmission.clutch_stiffness` (phys+0x1c4), `steering_ratio` (phys+0x270), `yaw_limit_alt` (phys+0x28c), `top_speed_limit` (phys+0x290).

## Eigenheiten des Originals, die so bleiben

- **Links und rechts verschieden.** Die Hinterachshilfe wirkt auf Datenrad 3 (−x, +y, hinten links) doppelt. In Rechtskurven trägt dieses Rad außen und das Auto bleibt stabil, in Linkskurven bricht das Heck unter Teilgas eher aus. `test_vehicle` prüft deshalb keine Symmetrie mehr.
- **Lenkwinkel rechts bis −51.7°.** 0x460970 kappt nur positive Werte bei 45° (`fcomp 45; test ah,5; jnp`), negative Werte bleiben Grenze·Eingabe·1.15.
- **Seitenkraft schiebt nach vorn.** 0x587830 zieht 0.5·sin(alpha)·Fy von Fx ab; da Fy dem Schlupf entgegen wirkt, hebt das einen Teil des Kurvenwiderstands auf.
- **Gleitzweig über den Schräglauf greift nie.** 0x587330 vergleicht tire[+0] (12, Grad) mit alpha im Bogenmaß.
- **Stillstand.** Bei v nahe 0 springt der Schräglaufwinkel, die Seitenkraft zittert; die Ruhedämpfung hält das Auto fast fest (Rest um 0.03 m/s). Am Hang bremst dieselbe Dämpfung das Anrollen stark.
- **Rückwärts mit Radschlupf** läuft der Motor nur knapp über der Wellendrehzahl: 0x46e440 und 0x46db60 prüfen den mittleren Schlupf vorzeichenbehaftet, Rückwärtsschlupf zählt dort als Schub.

## Vermutet oder bewusst abweichend

| Thema | Entscheidung | Grund |
|---|---|---|
| Rundung `_ftol_nocw` | schneidet ab | Bruchteil wird in 0x583ea0 separat mit Float_Truncate gebildet |
| Square axes `0x40bd40` | forward = normalize(forward), up = normalize(forward × left), left = up × forward, as the last thing in the substep: spin, wheels, bump stops and forces still use the turned axes | read: called at `0x477dfe` (simple car `0x474c3a`, props `0x5974cd`) after the whole step `0x46aa40` |
| Spielzustände | Rennen (`*DAT_0073619c == 4`) ab GO, davor Zustand 2/3 über `Vehicle::set_pre_race` (RaceSimulation im Countdown); Rennart über `Vehicle::set_mode` (Straße, Drag, Drift statt der Schalter [0x78a344]/[0x78a345]), CarState+0x3c0 from the option Stability Control (below), car+0x38 über `Vehicle::update_reset_state` (0x42a530; Zustand 1/2 schaltet body+0x130/+0x134/+0x138 und Aero ab), car+0x86c = 0 | Werte zur Laufzeit |
| Zufall der Startfreigabe 0x564a80 | derselbe Xorshift, Zustand des Autos statt des globalen 0x6f227c | wiederholbare Läufe |
| Countdown für KI und Prüffahrer | Handbremse 1, kein Gas (eigene Regel in `RaceSimulation`) | ob die KI im Original vor dem Start Gas gibt, ist nicht gelesen |
| Bremsschalter car+0x3c→+0x1c | 0 (Bremsmoment ·0.15 bei Rückwärtsschlupf aktiv) | Wert unbekannt |
| 0x47ac00 vor den Anschlagstößen | liefert 0 | nicht gelesen |
| State after a reset | neutral, clutch closed (state 3), engine at 1000 rpm; the start line keeps neutral until GO, only then the clutch opens for first gear | 0x464c80, 0x4782c0, 0x4616b4 |
| Zufall 0x46d760 | eigener Zustand je Auto aus dem Namen | Original global; so sind Läufe wiederholbar |
| Uhr | eigene Uhr `time_` statt DAT_0073ad34·0.00025 | Begrenzer |
| Contacts for stamp and reset state | one count per wall or car contact and step (`resolve_contact`, `collide`) | the original counts pairs of its GJK collision system (0x467220, 0x4672a0) |
| Walls | contact search below; pushed out after the step instead of stopping at the time of impact | `GroundHit::is_wall` only counts as "no ground" |
| Handschaltung | Gangwunsch = aktueller Zielgang ± 1 über RealDriver+0x1d4 | Tastenhandler 0x461e10 ff. nicht gelesen |

## Size of an impulse: the inertia stays in model axes

An oddity of the original. The size of an impulse is the closing speed divided by the sum of 1/m + n·((I⁻¹(r×n))×r) of both bodies. `0x46ba50` calculates this term from an arm r and a normal n in world axes, but the inverse inertia I⁻¹ comes in model axes. For a car `0x46a0c0` takes it from the rigid body (+0x150, or +0x190 when +0x138 is set) and only scales it by 0.4 (1.0 after a crash). So the same hit is stronger or weaker depending on which way the car points.

It holds for every contact. Walls, cars and street props all go through `0x592fd0`, `0x46b790` and `0x46bae0`, which calls `0x46ba50` for each of the two bodies without asking for their type (`0x46be36`, `0x46be5c`). The matrix comes from slot +0x5c of the vtable: car `0x46a0c0`, street prop `0x5951a0`, track polygon `0x466780` (all zero).

| RX7 at 20 m/s straight into something fixed, contact 1.8 m in front of and 0.6 m above its centre of mass | Original | re-nfsu |
|---|---|---|
| Car points along x | 35.95 | 35.95 |
| Car points along y | 25.89 | 25.88 |

The values of the original come from its machine code (`0x46bae0`) run in a CPU emulator. Until NFS-6992 the rebuild turned the inertia with the car and gave the same impulse for both.

Only the size is affected. The spin that follows from the impulse uses the turned inertia (`0x585810`). Rebuilt in `Vehicle::collision_term`, test `contact_impulse_inertia_not_turned`. For street props: [module-street-props.md](module-street-props.md).

## Vertical part of an impulse

`Contact::ResolveImpulse` 0x46bae0 has one factor on the upward part (z) of an impulse, 0.25 (0x6b7268, its only two readers are 0x46c572 and 0x46c5a1). The byte +0x15 of a body is its type: 0 car (vtable 0x6c8798), 1 street prop (0x6b8b18), 3 track polygon (0x6c8720).

| Contact | Upward part on the car | Where |
|---|---|---|
| Car against a track polygon (wall) | unchanged, up and down | 0x46c531 to 0x46c568 finds no car to scale, the jump 0x46c59b leaves both impulses alone |
| Car against a street prop whose counter +0x130 is above 0 | times 0.25, and 0 if it points down | 0x46c536 to 0x46c5c2 |

The counter +0x130 counts the contacts with a wall: 0x465640 raises it (0x4656ea, 0x465766) when 0x466500 finds a track polygon with |normal z| < 0.1 (0x6cc7b8) in the pair, and lowers it when the contact ends (0x465750).

No other place shortens the z part of a car against a wall: the friction part has its own factor for walls, 1.0 (0x6b7264, at 0x46c1c0), and `ApplyImpulse` 0x46a260 scales all three parts alike. Until NFS-6930 the rebuild applied the 0.25 to every wall contact of a car.

## Bounce at a wall

0x46c620 (called at 0x46bde0) halves the restitution of a contact (0x6b7254, so 0.05 instead of 0.1) when all of this holds:

- One body is a car, the other a track polygon with |normal z| < 0.1 (0x6cc7b8). A street prop never counts, also not one that holds like a post.
- |cos| of the angle between the arm from the centre of mass to the contact (normalised, 0x567370) and the forward axis of the car (0x46a220: car+0x90) is below 0.9 (0x6b7250).

So a car that scrapes along a wall or meets it with a corner sticks to it more than one that drives into it head on. Rebuilt in `Vehicle::resolve_contact`, test `dynamics_wall_bounce`.

## Sliding along something that does not give way

A contact counts as one with a fixed body when one side has 1/m = 0 (vtable+0x58) and the other is a car (type 0) whose friction is 0.3 and whose up axis has a z part above 0.7 (0x6cca04; 0x46c00c to 0x46c098, car+0xb8). Two bodies have 1/m = 0:

- a track polygon, always
- a street prop as long as it still stands (prop+0x15c is not 0, 0x595170). Once it has come loose it has its mass and the normal contact.

**Friction:** 0.1 (written at 0x46c09b) in place of the larger value of the two bodies. A car on its side keeps the 0.3. Rebuilt in `Vehicle::against_fixed`, test `wall_slide_friction`. The sound of a hit takes the direction of its impulse from the same value.

**Brake:** above 30 m/s (0x6ccac0, whole speed of the car) an impulse of 0.4 (0x6b7258) against the motion of the car is added to the one on the car, x and y only (0x46c223 to 0x46c301). It slows a car of up to 1.85 t by 0.22 m/s per contact. The sign is easy to misread: 0x6cc8a8, which 0x46c28d divides by the speed, is -1.0, so the impulse points backwards. The code also has a softer value, 0.025 (0x6b725c) times the speed, for up to 16 m/s. The limit of 30 m/s makes it unreachable.

**Arm:** in the same case the arm of the car is multiplied by |J| / (|J| + speed / 1.75) (0x6b7260, 0x46c31e to 0x46c34a), with |J| the impulse before the brake. The condition before it, |J| + speed above 1, always holds above 30 m/s. A light touch at 40 m/s keeps only a few percent of its arm: at high speed a wall slows a car but hardly turns it. The damage gets the short arm as the place of the hit (0x46a31e).

Rebuilt in `Vehicle::apply_fixed_impulse`, tests `wall_slide_brake` and `wall_slide_turns_less`. The original also treats a car without a rigid body as fixed (0x46a080). Here every car has one.

## Arm of a crash

A car with all four wheels on the ground (car+0x3cc == 4) takes the impulse of a crash at an arm without its part along the car's up axis car+0xb0 (0x46c3f3 to 0x46c52a, each of the two bodies by itself). It turns, but the hit does not tip it over. The impulse itself is computed with the full arm.

This holds only while the contact pair is marked at +0x10. 0x465eb4 sets the mark when the contact brings a car into reset state 1: impulse of 30 or more, one of the cars in state 0 until then, and the other body is a car or a train (type 4, 0x4663d0). Walls and street props never get there. A new pair starts without the mark (0x4656b7).

Rebuilt in `Vehicle::collide` for two cars (`Vehicle::crash_arm`), test `dynamics_crash_stays_flat`. Different here: the mark of the original lasts until the two bodies part, the rebuild has no pairs and shortens the arm for the crashing hit alone. Trains are not in the game yet.

## Contact search

Which cars and walls touch, as in `Speed.exe` 1.4. Sources: the decompiled functions named below, read only.

| Original | Here |
|---|---|
| Body of a car: the convex hull `<NAME>_CV` of `Cars/<NAME>/GEOMETRY.BIN` (chunks 0x39200..0x39202, loader 0x472b00, chosen by name 0x57f0d0), around the centre of mass (0x469b00, 0x472e40) | the same hull (`assets/collision_shape`, `physics/convex_hull`, `CarInfo::hull`); without one a box of the dimensions |
| Body of a wall: one per track polygon, the face and 1.0 m behind it (0x46a440, 0x473480, thickness 0x6b7270) | the same slab (`ConvexHull::slab`), for the flag 2 polygons (the original builds a body for every polygon near the car, road polygons included: 0x469810, distance filter 0x469a00) |
| Distance of two bodies by GJK (0x471de0), then the time of impact within the step (0x467700); contact points from GJK | overlap test by separating axes after the step (`hull_overlap`), shortest horizontal move apart; the contact point is the car's deepest points, or the part of the wall face inside the car when a wall end sticks into a side |
| Sphere test before GJK (0x467390): a wall counts only while the car's centre of mass is in front of its face | the same test, then a radius test |

The bodies are the same in both, what differs is the moment inside one step. The original stops at the time of impact, here the car is moved out after the step (at 60 Hz at most 1.3 m of travel at 80 m/s, the car is 4.4 m long).

Until 2026-12-27 the walls were tested against two spheres of 1 m radius and cars against each other as flat boxes of the dimensions. Measured against the hulls, this was wrong by:

| Case | Two spheres | Hull |
|---|---|---|
| Half width at the middle of the car (GOLF), a wall end or post against the side | 0.00 m, went 0.88 m into the car | 0.88 m |
| Front, head on (MIATA) | 2.30 m ahead of the model origin, hit 0.46 m early | 1.84 m |
| Corners of the SUV | up to 0.59 m inside the wall | contact |
| Traffic BUS, 12.5 m long | up to 4.21 m inside the wall | contact |
| Under the road: walls of the level below (TRACKB1003 bridge, ramp on 1105) | reached, needed an own rule (card 3514) | the GOLF hull starts 0.183 m above the model origin, so never reached |

Reference numbers of the game data (test `collision_car_shapes`): GOLF hull 41 points and 78 triangles, x -2.167..2.073, y -0.885..0.887, z 0.183..1.269 m. The hulls of the scenery props (`CS_*`, `ZCS_*` in TRACKB): [module-street-props.md](module-street-props.md). Not rebuilt: the bodies of the other polygons (flag 0 road: bottoming out; flag 8). 0x57f020 can look for a second hull for a widebody kit, but there is none to find: every car's GEOMETRY.BIN holds only the shape `<NAME>_CV` (all 35 checked, CIVIC has it twice), and TRACKB1001 has only `ECLIPSE_CV` besides the props.

## Beläge (Karte 3524)

`physics/surface_table`: Tabelle 0x6ef2f0 der Speed.exe 1.4, 29 Zeilen zu 0x94 Byte, davon die drei Spalten, die die Radphysik liest: Haftung +4 (0x5878a2), Gleiten +8 (0x587546), Rollwiderstand +0xc (0x5871af, Faktor auf 0.002 * Radgeschwindigkeit). Die Strecken benutzen auch die Beläge 12 bis 16 und 25 (Bodenpolygone: 15 mit 6387, 16 mit 54494, 13 mit 2258); auf 13 bis 15 greift ein Auto 4 % weniger. Der Rollwiderstand wirkt nur auf die Drehung des Rads (auf 14 anderthalbfach); weil die Längskraft aus dem Antriebsmoment kommt, bremst er das Auto selbst kaum. Test `surface_table`, `surface_physics`.

## Stability control and shift assist

Code: `physics/vehicle_driver_options.cpp`, tests `tests/test_driving_aids.cpp`. Read in the disassembly of Speed.exe 1.4.

**Stability control.** The options menu stores it at 0x758964 (toggle 0x4d0180, text 0x4d0030): 0 is "On" and the default, 1 is "Off". The race copies it to car+0x400, which is CarState+0x3c0 (0x431020). On is how the engine has always driven, so the race hashes of the default did not change. Off changes this:

| Address | Effect of Off |
|---|---|
| 0x47777b | Base grip 1.0 instead of 0.85 on all wheels |
| 0x477960 | The extra 0.5 on a pulled handbrake only comes above 0.3 rad slide angle and below 80 mph |
| 0x4773f0, 0x42a0c0 | The rear grip help (phys+0x284) is gone, except for about two seconds after a contact (points at 0x706450) |
| 0x477c1c | Yaw torque limit from phys+0x28c instead of phys+0x288. Where it is 0 (RX7, GOLF, SKYLINE): 20 while the car turns out of a slide of more than 0.1 rad, else none |
| 0x5872b0 | Rear wheels have 15 % less sliding and static grip up to 30 mph, all of it from 50 mph; not for a locked or backwards turning wheel |
| 0x46d19f | Engine brake in gear times 0.4 |

Two more places read the value: the DriveCameraMover (0x489c03), which the shipped game does not use and which is not built, and the MellowMover (0x474da0), where it has no effect here because only opponents drive with it. The option only counts for the player's car; the computer (`-autodrive`, `-autopilot`) drives with it on.

**Shift assist.** It is the gearbox type RealDriver+0x284 in a drag race (0x4be9a0, 0x4beca0): 1 "On" is the manual gearbox of `module-drag.md`, 3 "Off" gives the clutch to the driver.

- The clutch follows the pedal at once (0x46dac0): above 0.95 closed, below 0.05 open. The drive train no longer moves it (0x46dfa0, 0x46db7f) and the throttle always counts in full.
- A gear only goes in while the clutch is open. Otherwise the shift is missed (0x46e894): "Missed Shift!" and no throttle for 0.45 s (0x46dec3). A good shift is rated by the engine speed before the clutch opened.
- Into and out of neutral and reverse the car still shifts by itself (0x4616e6), so the start works as before. The engine stays in this state until the gear is in; the original looks again every frame.

## Offen

- Drift- und Dragmodus (`DriveMode`, Test `dynamics_drift_drag`):
  - Drift: `upgraded(..., DriveMode::Drift)` mischt nach 0x57f2b0 Masse (Zeile[9 + Gewicht]), Bodenträgheit +0x160 (Zeile[13 + Gewicht]) und Reifengriff (vorn 1 - Zeile[4], hinten Zeile[4], je mal Zeile[5 + Reifen]) zur Serie zurück und rastet +0x1c0 auf Zeile[18] (Heck 0.825). Die Schleife über die Reifen läuft laut Maschinencode genau einmal. Im Fahren: Grundgriff 1.0 statt 0.85, keine Heckhilfe 0x4773f0, Gegenlenktabelle 0x705f34, Gierdämpfung 0x479350 je Teilschritt mit Stand vom Bildanfang (Spalte = Schwierigkeit, Paartabelle 0x779aa4 in der eigenen Exe), Gleitfaktor wheel+0x180 der Hinterräder aus 0x705e1c.
  - Drag: Grundgriff 0.85 und Heckhilfe bleiben. 0x479290 hebt die Front: Moment -k um die Linksachse, k = Vorwärtsbeschleunigung (car+0x80 nach 0x426930) mal 1.5, begrenzt auf -3..4, mit Nitro 7, nur unter 5° Schräglauf. In den ersten 0.5 s Nitro (Engine+0x88 = Zündzeit, gesetzt in 0x4774a0) Motormoment mal 1.5 (0x46cff0) und Griff mal 0.6.
  - Motorhitze, Startlinie und Schaltbewertung 0x46e940 im Drag: `docs/module-drag.md` (das Drag-Getriebe ist die Handschaltung +0x60 = 1, ohne Schalthilfe 3).
  - Offen: die dritte Art [0x78a346] mit fester Dämpfung -25 (0x479510, Schalter ungeklärt), 0x47a090 ist kein Startassistent, sondern eine Messfahrt fürs Debugging (Schalter 0x735fb0, 0-60-Messung) und wird nicht gebraucht.
- Startimpuls 0x479640: Teil 1 (Griff mal 1 + DriveTrain+0x68 / Spalte) ist nachgebaut. DriveTrain+0x68 schreibt nur die Drag-Schaltbewertung 0x46e940 (0x46e968..0x46ea1c: 0, 0.5, 0.85, 1, −1), im Straßenrennen bleibt es 0 (`module-drag.md`). Rücksetz-Schonzeit 0x4280a0 und Rennzustand 0x736194 == 4 sind nicht abgefragt (gilt immer).
- Anfahren (Karte 3474): Der Abstand zum geloggten Lauf aus Caliko06 `docs/re/accel.md` (SKYLINE mit Teilen nach 1 s 9.9 m/s, bei uns 7.6 m/s) bleibt. Auf Anweisungsebene stimmt die Kette: Raddrehträgheit 0.01 (0x477100 schreibt 0x6f076c je Bild nach wheel+0x2c, gelesen in 0x587170 und 0x478570), Motorträgheit phys Motor +0xc (0x46cf80, Faktor 0x6b7240 = 1.0), Kupplung 0.04·c·Δomega in rad/s (0x46e270), Haftzweig −Schlupf/(r·h). Im 1. Gang gehen damit rund 28 % des Radmoments in Rad- und Motordrehung (4 · 0.01 / r² = 0.375 t, 0.0002 · (i·fd)² / r² = 0.345 t zur Masse 1.2 t). Das Modell in accel.md, das den Lauf trifft, rechnet ohne Drehträgheit und mit 1.05. Der Lauf selbst ist kein Beleg für das ausgelieferte Spiel: accel.md Abschnitt 6 nennt offen, ob das ausgelieferte Spiel mit demselben Spielstand 3.1 bis 3.3 s fährt (Referenzlauf unter Wine steht aus), und `feel_patch_plan.md` ("Not in this plan") sagt, dass der "Original mode" des Browser-Ports nicht das ausgelieferte Spiel ist, sondern mit denselben Patches läuft.
- Handbremsen-Haltezeit RealDriver+0x280 (0x461a6d..0x461ac8): solange die Zeit läuft und das Auto fast steht, ist die Handbremse 1. Wer sie setzt, ist nicht gelesen.
- Leistungsklasse: Werte des Spiels zum Abgleich liegen im Speicherabbild nicht vor.
- Nitro: Tank, Zünden, Stop und Motorzuschlag (Tabelle 0x6fff34) nachgebaut (`Vehicle::nitrous_update`, Test `dynamics_nitrous`). Aus dem Code gelesen brennt ein Druck den ganzen Rest nach Abzug eines Schusses; ob das Spiel sich so anfühlt, ist ungeprüft. 0x479e20 ist kein Nitro, sondern eine verschleierte Tempoprüfung (XOR-Werte gegen die theoretische Höchstgeschwindigkeit). Offen: Flammen.
- Driving aid 0x42a860: the gate car+0x1c is the racer's race record (`RacingCar`, constructor 0x4333c0; +0x14 is the race progress). 0x434a80 creates one for every player and AI opponent each time a race is set up (call at 0x422047, whatever the mode), traffic has none. So this gate is open in every race, and the angle decides.
- The angle of 0x42a860 comes from the driver, vtable+0x80 (car+0x30), and the routine returns at 0. The player's driver (vtable 0x6c8ad0) has 0x425050 there, `xor ax,ax`. The computer driver (0x460150) returns 90 degrees to either side only while its byte driver+0x220 is set. The executable has two places that write this byte, both write 0 (constructor 0x45dc33, 0x45384c); the only setters with 1 at that offset belong to sound objects. So in the original the torque never acts, for nobody. The rebuild fed it the steering angle, for everybody until NFS-7120 (a car that backed up stood on its nose), for opponents driving forwards until NFS-7200. Test `opponent_car_turns_like_the_players`.
- Motorwackeln 0x46ccc0 (Engine+0xa4..+0xbc, Verbraucher unbekannt).
- Wandreaktion: Der Stoß folgt jetzt Contact::ResolveImpulse 0x46bae0 mit den Stoßwerten von CarCollisionBody (Stoßzahl 0.1, Reibung 0.3, an festen Körpern 0.1: "Sliding along something that does not give way", Stoßmasse mindestens 1.85 t, Trägheit mal 0.4, Mindest-Δv 0.3 m/s, Anwendung 0x46a260/0x584f60; senkrechter Anteil: "Vertical part of an impulse"). 0x440e00 ruft nur die Kamera-Spline 0x493fbe auf (Querverweise im Abbild), Autos gehen über das Körpersystem 0x4655f0..0x46a930. Kontaktsuche: Abschnitt "Contact search". Offen: Wiederholung über mehrere Punkte. Auto gegen Auto: derselbe Stoß zwischen zwei CarCollisionBody (`Vehicle::collide`), Kontakt über die Hüllen beider Autos (`hull_overlap`), aufgerufen nach allen Schritten in `RaceSimulation::physics_step`. Der Stoßbetrag mit dem Spieler geht über `RaceSimulation::take_player_impact` an die Crashkamera (0x465d00: ab 30 verunfallt, ab 35 Sonderkamera 6). Der Unfallzustand wirkt nur in der Kamera; die Trägheit beim Stoß bleibt mal 0.4 (im Spiel 1.0 nach einem Unfall, car+0x38).
- Höchstgeschwindigkeitsbremse body+0x1e4 (phys+0x290, bei Serienautos 0).
- Upgrades: `upgraded(stock, UpgradeSpec)` baut BuildCarPhysicsInfo 0x575960 nach (alle elf Pfade und Junkman-Teile, Test `dynamics_upgrades` gegen die GOLF-Werte aus tuning.md). Danach wie 0x57f2b0 die Driftmischung (siehe oben) und der Abtriebszuschlag (Satz+0x7d0 + Satz+0x800) mal (Gewicht + Fahrwerk + Reifen) / 9. Gummiband: `Vehicle::set_power_scale` (car+0x404 über 0x479160) wirkt auf Motormoment und Gleit-/Haftgrenze; der Sonderfall mal 0.4 (car+0x86c) und die Bremse body+0x1e8 (bei Serie 0) fehlen.

## Messwerte (nfsu_test, FlatGround, dt 1/60)

| Fall | Ergebnis |
|---|---|
| RX7, SKYLINE, GOLF in Ruhe | Summe der Radlasten = m·g auf 0.1 %, Einfederung < 0.5 mm |
| RX7 Rechtskreis 15 m/s, Lenkung −0.25 | Querbeschleunigung 13.6 m/s², Wanken 1.80°, Federrechnung (k + 2·Stabi)·T²/2 ergibt 1.76° |
| RX7 Anfahren / Bremsen | Nase +0.013 / −0.022 (Nicken), Vorderfeder beim Bremsen 24 mm eingefedert |
| SKYLINE 0-60 mph | 4.67 s (vor Karte 3474 4.38 s), Schaltpunkt 1→2 7900 U/min wie accel.md |
| RX7 0-100 km/h, Bremsweg 100-0 | 5.22 s, 27.3 m (aus 100 km/h gleitend, `dynamics_benchmark`) |
| Kennzahlen (`dynamics_benchmark`, FPU 24 Bit) | siehe unten |
| Rückwärts mit Bremse aus dem Stand | Gang R, −5.6 m/s nach 2 s |
| Determinismus | zwei Läufe bitgleich (Position, Wanken, Raddrehwinkel) |
| Rennen 1001 und 1102 (KI, Autodrive) | alle Autos im Ziel |

Kennzahlen vor und nach den Korrekturen der Karte 3474 (`dynamics_benchmark`; quer = Kreisfahrt bei 35 m/s wie die Zeitfahrt-Rechnung, Bremsen = Verzögerung 35 auf 17.5 m/s):

| Auto | 0-60 mph | 0-100 km/h | v nach 1 / 2 s | Endtempo | Bremsweg 100-0 | quer | Bremsen |
|---|---|---|---|---|---|---|---|
| SKYLINE Serie, vorher | 4.38 s | 4.58 s | 6.6 / 13.8 m/s | 337.5 km/h | 29.1 m | 16.54 m/s² | 13.46 m/s² |
| SKYLINE Serie, nachher | 4.57 s | 4.78 s | 6.5 / 13.3 m/s | 337.6 km/h | 29.1 m | 16.58 m/s² | 13.46 m/s² |
| SKYLINE Teile aus accel.md, vorher | 3.57 s | 3.73 s | 7.9 / 16.6 m/s | 349.5 km/h | 22.5 m | 18.42 m/s² | 17.21 m/s² |
| SKYLINE Teile aus accel.md, nachher | 3.72 s | 3.90 s | 7.6 / 15.9 m/s | 348.9 km/h | 22.5 m | 19.04 m/s² | 17.21 m/s² |
| MIATA Serie, vorher | 7.45 s | 8.02 s | 3.2 / 8.3 m/s | 249.0 km/h | 33.4 m | 14.55 m/s² | 11.54 m/s² |
| MIATA Serie, nachher | 7.70 s | 8.28 s | 3.6 / 8.0 m/s | 249.0 km/h | 33.4 m | 14.42 m/s² | 11.54 m/s² |
| RX7 Serie, vorher | 4.55 s | 4.70 s | 4.4 / 11.1 m/s | 305.4 km/h | 33.3 m | 15.53 m/s² | 11.54 m/s² |
| RX7 Serie, nachher | 4.65 s | 4.78 s | 4.3 / 11.1 m/s | 305.1 km/h | 33.3 m | 15.36 m/s² | 11.54 m/s² |

Langsamer macht der Wegfall von 1.05 (rund 4 % mehr Zeit bis 60 mph), schneller das Abschalten der Ruhedämpfung unter Gas (MIATA nach 1 s 3.6 statt 3.2 m/s). Der Originallauf aus accel.md (SKYLINE mit Teilen 9.9 / 20.0 / 25.4 / 30.5 m/s nach 1 bis 4 s) wird damit nicht erreicht, siehe "Offen".

### Drag and downforce (NFS-4010)

Until NFS-4010 the forces of 0x462f90 were missing. The car was too fast at the top, had too little grip at speed and tipped onto its nose after a hard kick under the rear axle. The reference values come from Speed.exe 1.4 itself: constructor 0x476840 and frame step 0x4774a0 run in a CPU emulator on flat ground, without the game around them. GOLF, 44 m/s, full throttle, the ground under the rear wheels raised for 8 frames, values after 3 s (`vehicle_rear_kick_original`):

| Case | Original | Rebuild | Rebuild before |
|---|---|---|---|
| Lowest pitch, step 0.55 m | −29.2° | −29.6° | −43.6° |
| Lowest pitch, step 0.30 m | −14.7° | −14.9° | −22.7° |
| Lowest pitch, step 0.80 m | −29.2° | −29.6° | −68.3° |
| Speed after the 0.55 m step | 47.7 m/s | 47.7 m/s | 51.6 m/s |

The rebuild column is from before NFS-6303. Since then the front drive torque 0x479c30 is rebuilt and the 0.55 m step dips to −30.7° (0.30 m: −15.6°). The emulator run apparently never reached it (the routine needs car+0x3cc == 4; inferred, the script is not at hand).

With 0x462f90 switched off the original tips to −43.3° as well. Coasting and braking (GOLF, SKYLINE, RX7) slow down like the original to within about 5 %.

`dynamics_benchmark` with these forces (compare with the "nachher" rows above):

| Car | 0-60 mph | 0-100 km/h | Top speed | Braking 100-0 | Lateral at 35 m/s | Braking 35 to 17.5 m/s |
|---|---|---|---|---|---|---|
| SKYLINE stock | 4.67 s | 4.88 s | 315.1 km/h | 22.8 m | 23.62 m/s² | 19.09 m/s² |
| SKYLINE with the parts of accel.md | 3.83 s | 4.02 s | 329.3 km/h | 14.2 m | 34.49 m/s² | 31.82 m/s² |
| MIATA stock | 8.67 s | 9.32 s | 232.3 km/h | 27.8 m | 20.79 m/s² | 15.44 m/s² |
| RX7 stock | 5.00 s | 5.22 s | 277.9 km/h | 27.3 m | 21.21 m/s² | 15.67 m/s² |

Measured again with the closed clutch after a reset (NFS-6972). A start takes 0.03 to 0.17 s longer than with the open clutch before: after GO the clutch opens at three times its rate before first gear goes in, as in 0x46dd8a. `gearbox_start_from_grid` prints the starts after a countdown.

Belegbilder: `runde2-dynamics-*.png` (Rundkurs 1001, RX7 mit Autodrive: Wanken in der Kurve, Gieren).

## API für die Darstellung

`Vehicle` behält die bisherige Schnittstelle (`position`, `forward/left/up`, `velocity`, `speed`, `gear`, `rpm`, `reset`, `step`, `resolve_contact`, `world_matrix`). Neu oder geändert:

- `world_matrix()`: Zeilen vorn, links, oben der Karosserie inklusive Wanken, Nicken, Einfedern; Ursprung ist der Modellursprung (Schwerpunkt minus phys+0x0).
- `wheel_matrix(i)`: Zeilen vorn (mit Lenkwinkel), links, oben, Ursprung Radmitte; ohne Raddrehung. Raddrehung um die Querachse mit `wheel(i).spin_angle`.
- `WheelState`: `hub` (Radmitte), `contact`, `compression` (m), `steer`, `spin_angle`, `spin_rate`, `slip_speed`, `slip_angle`, `skid` (0..1, |Längsschlupf|/6 wie CarState+0x384), `sliding`, `locked`, `load`, `grounded`.
- `center_of_mass()`, `angular_velocity()`, `wheels_on_ground()`.
- `VehicleControls` unverändert; `brake` im Stand ist Rückwärtsgas (0x461a60).
- Entfallen: `Vehicle::kSubstep` (jetzt `kSubstepTarget` = 0.0044 wie 0x6ffe14).
