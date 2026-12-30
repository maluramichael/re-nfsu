# Modul Drag-Rennen (game/drag_*, hud/hud_drag): specification

Part of [module-drag.md](../module-drag.md).

## Spezifikation

Quellen: Ghidra-Dekompilat des Caliko06-Klons (Commit `78f6fc3`, `census/ghidra/decomp_*.c`, `census/names.tsv`,
`docs/re/race_setup.md`, `docs/re/rivals.md`, `docs/re/hud_input.md`, `docs/re/traffic.md`), nachgelesen am
Speicherabbild der eigenen Installation. Kein Code übernommen.

Markierung: **V** = am Maschinencode oder an den Daten geprüft, **I** = gefolgert, **U** = offen, **F** = an den
Spieldateien gemessen.

Globale Variablen stehen mit der Abbild-Adresse, die Ghidra-Adresse in Klammern.

| Abbild | Ghidra | Bedeutung |
|---|---|---|
| 0x78a334 | 0x78a344 | Dragrennen (Karriere und Schnellrennen), V 0x42fdac |
| 0x7361a0 | 0x7361a8 | Dragrennen, zweiter Schalter, V 0x42fdb8 (I: online) |
| 0x78a326 | 0x78a336 | option "Damage", V 0x4bedb0 |
| 0x78a3ec | 0x78a3fc | Schwierigkeit 0..2, V 0x476d97 |
| 0x78a3fc | 0x78a40c | row 0..2 of the pedal limits of the AI drivers, V 0x422523 |
| 0x78a377 + 0x38 p | 0x78a387 + 0x38 p | Getriebe je Spieler (0 Automatik, 1 Hand), V 0x460324, 0x4b56ac |
| 0x777b3c | 0x777b4c | Hauptmenü (1 Karriere, 2 Schnellrennen), V 0x476d8f |
| 0x736084 | 0x73608c | freies Lenken im Drag (Entwicklerschalter, 0), V 0x4605e0 |
| 0x73ad24 | 0x73ad34 | Uhr in Ticks, 4000 je Sekunde, V 0x46cb27 |

`car+0x28 == 1` heißt "volle Physik" (0x426110), nicht "Mensch". Im Drag haben auch die Gegner diese Art (V 0x425150),
Hitze, Schaltbewertung und Ausscheiden gelten also für alle vier Autos.

### 0. Aufbau und Ablauf

- Der Fahrer des Menschen ist ein `DragDriver` (Controller 2, V 0x45d660, ctor 0x4602c0). Er enthält einen `RealDriver`
  (vtable 0x6c8ad0, bei +0x250) für Pedale und Getriebe und leitet an ihn weiter (V 0x460230..0x4602b0). Den Spurwunsch
  führt der `DragController`.
- Gegner fahren mit dem KI-Controller 3 (V Tabelle 0x4260f8), nach dem Ziel auch das Spielerauto (Aktion 0x11).
- Rennzustand 3 ist der Countdown (drei Schritte zu 0.9 s, 0x6b79e0), 4 das Rennen.

### 1. Rennaufbau

`QuickRace::SetupDrag` 0x4b55b0 (V): Drag-Schalter, Rennunterart 1, Handschaltung für den Menschen, Startplätze 4 und 3
für die Menschen, danach Gegner (0x4b4040), Verkehr (0x4b3ac0) und Tausch der Startplätze (0x4b4610).

- **Startplätze** (V 0x4b55b0, 0x4b4610, 0x4b6300): vier nebeneinander (Marker `ForwardStartingPosition` 0..3), Spieler
  auf Platz 4, Gegner 1..3. Im Schnellrennen tauscht der Spieler mit einem zufälligen Teilnehmer, in der Karriere steht
  er auf Platz 1.
- **Ziel** (F): Marker `ForwardFinishLine`, 1609 bis 1684 m hinter der Startlinie, eine Runde (V 0x434270). Die Strecke
  ist offen.
- **Spuren** (V 0x456e90, F): Straßennetz 0x34121, Sektionskopf 0x27c Byte (+0x10 Knotenzahl, +0x270 sechs Schalter je
  Seite), Knoten 0x88 Byte (+0 Position, +0xc / +0x14 Richtung je Seite, +0x52 / +0x5e sechs Querablagen s16 in 1/256 m
  entlang (dy, -dx)). Auf allen sechs Strecken fallen die vier Startplätze genau auf vier dieser Spuren.

### 2. Eingabe

#### 2.1 Spurwahl

Tasten sind die Ereignisse 0xa6..0xa9 (V 0x4604d0, Auswertung 0x4605e0). Sie wirken erst ab 2 m/s (V, 0x70031c).
`DragController` 0x45d800 und `ChangeTrafficLane` 0x45d970: solange die Taste gedrückt ist, zielt das Auto auf die
fernste erreichbare Spur der Richtung, losgelassen auf die nächste Spur jenseits der Ausgangsspur (0x45d920). Ein
Antippen wechselt also um eine Spur.

Zwei Adressen aus dem Auftrag sind nicht Teil der Spurwahl des Menschen: 0x45cff0 plant die Spur der KI
(`AIAction::PlanTrafficLaneRoute`), 0x44a1e0 gibt nur den Zeiger 0x6c9a68 zurück.

#### 2.2 Handschaltung

In drag the player always shifts by hand (V 0x4b56ac, in the career 0x4b6057). It is gearbox type 1. With the option
"Shift Assist" off it is type 3 with a clutch pedal (`module-dynamics.md`, "Stability control and shift assist").

| RealDriver | Bedeutung |
|---|---|
| +0x1d4 | Gangwunsch: -1 Automatik, 0 R, 1 N, ab 2 die Gänge |
| +0x1dc / +0x1e4 | Gas / Bremse |
| +0x278 | Zustand "an der Startlinie" |
| +0x284 | Getriebeart (0 Automatik, 1 Hand, 2 Sport, 3 Hand mit Kupplung) |

Hoch (0x461e70) und runter (0x461f40) ändern den Gangwunsch beim Drücken um eins, gerechnet vom Wunsch aus. Aus N führt
"runter" nicht in R. "Missed Shift!" (0x75941dc1) gibt es nur mit Art 3 (V 0x46e894).

#### 2.3 Startlinie (V 0x4607f0, 0x4616b4, 0x461510, 0x4615b0)

```
vor Grün:  EnableStartLineState: +0x278 = 1; je Bild Gangwunsch = N und Bremse = 1, Gas frei
bei Grün:  DisableStartLineState: +0x278 = 0; SetLowGear: Gangwunsch = erster Gang
```

The start line is not drag-only: `Race::SetRaceStage` 0x434b50 calls EnableStartLineState for every driver until
stage 4 (GO), in every race mode. Without it, a car that is let go by the momentum hold rolls off in first gear
(0.6 m during the countdown with a tapped throttle).

N nach 1 ist ein Hochschalten und wird bewertet: die Drehzahl im Moment von Grün zählt gegen die Anfahrdrehzahl
`up_rpm[1]`. Ein Frühstart ist nicht möglich, eine Strafe dafür wurde nicht gefunden (U).

### 3. Schalten (DriveTrain)

| DriveTrain | Bedeutung |
|---|---|
| +0x38 / +0x3c | Zielgang / eingelegter Gang |
| +0x44 | Kupplung: 0 lösen, 1 offen, 2 schließen, 3 geschlossen |
| +0x64 | Beginn des Schaltschubs in s, 0 = keiner |
| +0x68 | Schaltgüte q |
| +0x80 + 4 g | Hochschaltdrehzahl `up_rpm[g]` |
| +0xd8 / +0xdc | Fensterfaktor Mensch / Kupplungsfaktor Gegner |
| +0xe0 | Leistungsklasse 0..3 |

#### 3.1 Schaltgüte (0x46e940, V)

Bei jedem Hochschalten, auch N nach 1 und auch bei den Gegnern (0x46e72c). u ist die Hochschaltdrehzahl, W das Fenster
aus Tabelle 0x6fff60 (Leistungsklasse mal Gang) mal Fensterfaktor.

| Drehzahl | q | Meldung (V 0x4a4a50) | Sprachtext |
|---|---|---|---|
| u bis u + 0.05 W | 1.0 | Perfect Shift! | 0x0598b065 |
| u - 0.475 W bis u | 0.85 | Perfect Shift! | 0x0598b065 |
| u - 0.95 W bis u - 0.475 W | 0.5 | Good Shift! | 0x27d2dd45 |
| darunter | 0 | Short Shift! | 0x2303d76c |
| ab u + 0.05 W | -1 | Over Rev! | 0x27d75cd8 |

Fensterfaktor (V 0x476d97): Mensch im Schnellrennen 3.0 / 1.5 / 1.0 je Schwierigkeit, in der Karriere 1.0. Gegner:
Kupplungsfaktor 0.4 / 0.8 / 1.0 (V 0x476dcc).

#### 3.2 Wirkung von q (V)

- **Kupplung** (0x46dfa0): q > 0 kuppelt um (1 + q) schneller, q < 0 ab dem zweiten Gang mit Faktor 0.35.
- **Schub** (0x46dc98, 0x46df05): Gasfaktor `1 + (0.5 - t) / 0.5 * q * 2`, solange positiv. t läuft ab dem
  Schaltwunsch (der erste Schritt mit geschlossener Kupplung setzt die Uhr). Nach 0.5 s enden Schub und Güte.
- **Griff** (0x479640): q > 0 gibt allen Rädern mehr Griff (`module-dynamics.md`).
- **Hitze**: im ersten Gang mit q > 0 steht die Hitzeuhr.

Die Automatik der Gegner schaltet bei `min(up_rpm[g] + Versatz, Begrenzer)` (V 0x46d700). Der Versatz ist je Gang ein
Zufall aus den Grenzen in RacerAITuning je Können (V 0x476e02, 0x46d760); Können 0 wird nicht übernommen.

### 4. Motorhitze (0x46ca90, V)

| Engine | Bedeutung |
|---|---|
| +0x8c | Hitze h, 0..1 (nach einem Unfall 1.5) |
| +0x90 | Zeit der letzten Rechnung |
| +0x94 | Motorschaden |
| +0x98 | seit wann h >= 0.95 |

```
nur im Drag und ohne Motorschaden:
    vor Grün oder (erster Gang und q > 0): Uhr steht
    r = Drehzahl >= Redline ? 0.35 : -0.1                  // je s, Nitro heizt nicht
    wenn r < 0 oder h < 1: h += r * dt;  h = max(h, 0)
    wenn h < 0.95: Merker löschen
    sonst nach mehr als 1 s über 0.95: Motorschaden
```

Über h = 0.7 wird der Antriebsanteil des Moments mal `(1 - (h - 0.7) / 0.3) / 1.1` genommen (V 0x46cff0): knapp über 0.7
sind das 0.909, bei 1.0 null. Von 0 bis zum Schaden sind es gut 3.7 s an der Redline.

### 5. Ausscheiden und Ergebnis

- (V 0x43577c, 0x465d9c) Je Bild: Totalschaden gibt Status 7 "Totaled!" (0xe1279c38), sonst Motorschaden Status 6
  "Blown Engine" (0xa4c878f6). Ausgeschiedene bekommen von hinten den ersten freien Platz.
- Totalschaden: Stoß (|Δv|, höchstens 50) ab 35 (0x6b72c8), gegen einen Zug schon ab 15 (0x6b72cc). Dabei h = 1.5.
- **Trains** (V 0x465dd6..0x465df9): the lower limit counts when the other body is of type 4 and its model has the name
  hash 0x24cebc53 = `TrainEngine` or 0x427a6453 = `TrainCar`. Both names stand in Speed.exe (0x6ba578 and
  0x6cac00) and give these hashes with `string_hash`. A train is no car for the damage of 5a (0x4663a0 asks for two
  bodies of type 0), so only the parts near the hit break. `DragRace::impact` knows trains as `CrashInto::Train`.
  A train crosses the road on 1201 only: [module-train.md](../module-train.md).
- Ergebnis (V 0x49cc70): "FINISH TIME" 0xf9d7f4c2, "TIME BEHIND" 0xab44ed8b, "TOP SPEED" 0x5d304669, "PERFECT SHIFTS"
  0x680ac597 als `%d/%d`, "PERFECT SHIFT %" 0x50b14e9. Gezählt wird jede Hochschaltung, perfekt heißt q > 0.5
  (V 0x433d45).

### 5a. Damage (V)

Addresses as Ghidra shows them. In a drag race the category Car of the pause menu (0x4c1dc0) has one row, "Damage"
(0x574dd47c). Its handler 0x4bedb0 flips the flag 0x78a336, redraws the damage of every car at once and saves the choice
in 0x75896c, from where every race setup takes it (0x4b4a5f, 0x4b5640). The flag only changes how cars look: "Totaled!"
comes with both values.

- **The car takes hits.** Each racer has a damage object (car+0x868, 0x58d750) with 32 sectors around its outline, level
  0 to 1. Every impulse on the body (0x46a260, after the limit for light cars) goes to 0x58d930 with its point: amount =
  impulse * 0.013, nothing below 0.05 or with the flag off. The sector of the point gets the whole amount, the four on
  each side half of the one before. A hit below 0.2 never takes a part to its next stage (0x58da60).
- **Sector of a point** (0x58d420): the two diagonals of the box around the car part front, right, rear and left, each
  side has eight sectors.
- **Parts** (table 0x6f0404): mirrors, plates, lights, windows and radiator belong to the sector of their marker in the
  solids (0x58d800). A part shows stage 1, 2 or 3 from level 0.25 / 0.5 / 0.75 on, headlights from 0.25 / 0.35 / 0.5,
  tail lights from 0.25 / 0.45 / 0.65. A car without the marker keeps the part: SUPRA and PEUGOT have none for mirrors
  and windows (F), and no car has one for the front plate (F).
- **What one sees** (0x58db20): the panes change to WINDOW_DAMAGE0..2 and WINDOW2_DAMAGE0..2 (0x56ca60). Mirrors and the
  rear plate are not drawn from stage 2 on (0x56f4eb, 0x56f8a7). Each new stage throws glass, strength 0.1, 0.4 or 1
  (0x569a00, groups CARFX_BREAK_*). The game files have such emitters only for lights and windows (F). Hardly any shard passes the
  alpha test of our particle renderer (texture XETT_GLASSB, reference 0xaa of 0x40f3d0). Whether the original shows them
  is open (U).
- **When:** only once the car is totaled (0x465d00). If it hit another car and belongs to a human, all sectors go to 1
  and everything breaks (0x466309 -> 0x58dbe0). At a wall, and for the opponents, only the parts near the hit break. A car
  that is put back on the road is repaired, a totaled one is not (0x42ddc0).
- **No effect on driving:** 0x477cd9 lowers the limit of the top speed by up to 3 percent, but that limit is 0 for every
  car (`module-dynamics.md`). Smoke of engine and radiator (0x428d5f) has no emitters in the game files (F).

### 6. Gegner (V, soweit nachgebaut)

**Pedal limit** (V): a table with three rows, 0.93 / 0.97 / 1.0 (0x6b7c20). When an AI driver is created he gets the
value of the row in [0x78a3fc] (0x422523), and the last step of his pedal calculation cuts the throttle to it (0x45fffe).
Who sets the row:

- Quick race drag: the difficulty (0x4b5951). Every other quick race: row 2, so no limit.
- Career: EventDesc +0x148, the same for all three difficulties (0x4b5f73). Row 0 in the drag events 4, 9, 11 and 17,
  row 2 in every other event (F).

From heat 0.7 on no throttle and no nitrous (0x45ffb0).

The original plans a route over several lanes (0x45cff0, search 0x45afd0). Ours does the same with rules of its own, see
"Abweichungen".

### 6a. Crossing traffic (V)

There is no emitter of its own. The name "CrossTrafficEmitters" (0x6b7d18) has no reader, and 0x5ab010 only takes a
snapshot of a spawn point (called from 0x598510 for each record of chunk 0x34124). Cars that cross the drag strip are the
normal traffic from the spawn points in the side streets (`module-traffic.md`, window rule 0x599fc0). At 50 m/s the
window is only 20 m long, so most of them come out beside the player and cross behind the player, in the original too.

In race direction 1202 has no spawn points and 1210 allows none of its eight. With heavy traffic the test counts
crossings on 1201, 1206, 1207 and 1214.

### 6b. Drag cameras (V)

Chunk 0x3b200 in TRACKB (loader 0x483080, parser 0x482f00): 0x12345678, version 4, then keys of 0x4c bytes
(`assets/drag_camera_keys.h`). "DragCameras.bin" is only the path a developer tool saved to (0x482fc0). 1201 and 1210
have the same nine keys, the other tracks an empty chunk.

- Selection 0x42fc00: the last key behind the car (0x480230). Type below 2 or 0x11 is the normal camera. The camera keys
  have type 0x15 in the files, and the mover that plays them is 0x14 (ctor 0x48c990, 0x48ce30, 0x48d3b0). The movers 0x13
  (0x48c280) and 0x15 (0x48d6e0) are never created.
- Eye and target each stand in the world or hang on the car, go from a first to a second value over the length of the key,
  and can take over the picture of the camera before instead of cutting.
- **The released game never shows them:** the switch [0x700b5c] is 1 in the file and the code only ever writes 1
  (0x4be7d2). The pause menu still offers "Drag Cameras" as a fourth choice (0x4be510). Footage of the PC version shows
  none.

### 6c. Track line (V)

`drag_HUD_test.fng` has a group with `TrackMapStart`, `track_map_line` and `TrackMapFinish`. It lies right of the screen
(x 505 and more, visible is up to 320), the line has alpha 0, and its picture `track_map_line.tga` is not in the files.
`SetupDrag` 0x4b55b0 turns the map off (mode 6). So the original never shows a track line.

### 7. HUD (Paket `drag_HUD_test.fng`, V 0x42b3e4)

- HudTachDrag 0x4a3f00 / 0x4a4a50: Nadel aus Drehzahl durch Höchstdrehzahl, Gangzeichen, "Blink" auf der Redline bei
  q < 0, Schaltmeldung mit Skript "ZoomIn".
- Schaltlicht: sichtbar ab `u - 0.95 W`; ab `u - 0.475 W - 1500` "PulseBlue", ab `u - 0.475 W` grün "PulseGreen", über
  `u + 0.05 W` rot "PulseRed".
- HudEngineHeat 0x4a5860 / 0x4a5b60: `heat_1..heat_n` mit n = h * 8, über 4 blinkt die Warnung.
