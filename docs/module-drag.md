# Modul Drag-Rennen (game/drag_*, hud/hud_drag)

Nachbau des Dragrennens von Speed.exe. Aufruf `nfsu.exe -mode race -event drag -track 1201` (Strecken 1201, 1202, 1206,
1207, 1210, 1214) oder aus dem Menü.

Bedienung: Pfeil links und rechts wählen die Spur (kurz antippen: eine Spur, halten: weiter), A / Einfg schaltet hoch,
Z / Entf runter, Gas, Bremse und Nitro wie sonst. Gelenkt wird nicht.

## Stand des Nachbaus

| Datei | Inhalt |
|---|---|
| `engine/physics/drag_shift.{h,cpp}` | Regeln ohne Zustand: Schaltfenster, Schaltgüte, Meldung, Schaltlicht, Motorhitze, Schub |
| `engine/physics/vehicle.{h,cpp}` | Startlinie, Bewertung beim Hochschalten, Schub, Hitze im Antrieb (nur `DriveMode::Drag`; the start line works in every race mode) |
| `engine/game/drag_lanes.{h,cpp}` | Fahrspuren aus dem Straßennetz der Strecke (Chunk 0x34121) |
| `engine/game/drag_race.{h,cpp}` | Startaufstellung, Spurwahl, Gegner, Ausscheiden, Zähler für HUD und Ergebnis |
| `engine/game/drag_path.{h,cpp}` | search for the way of an opponent: walls, traffic, rivals, over several lane changes |
| `engine/game/traffic_forecast.cpp` | where a traffic car will be in the next seconds, also on its way across the road |
| `engine/assets/drag_camera_keys.{h,cpp}`, `engine/scene/drag_camera.{h,cpp}` | cameras of the track (chunk 0x3b200), an option |
| `engine/scene/car_damage.{h,cpp}`, `car_windows.{h,cpp}`, `app/race_damage.cpp` | broken parts of a totaled car, the option "Damage" |
| `engine/hud/hud_drag.cpp` | Schaltlicht, Schaltmeldung, Motorhitze, Nadel über `drag_HUD_test.fng`, track line (an option) |
| `app/race_mode.cpp` | Handschaltung und HUD-Werte |
| `engine/frontend/race_results.cpp`, `post_race_screens.cpp` | Rangliste, danach Statistik (`PostRaceStats.fng`) |

Tests: `tests/test_drag.cpp` (`drag_shift_rules`, `drag_launch`, `drag_manual_shift`, `drag_engine_blows`),
`tests/test_drag_race.cpp` (`drag_setup`, `drag_lane_change`, `drag_player_race`, `drag_ai_race`, `drag_ai_setups`,
`drag_career_pilot`, `drag_way_around_obstacles`), `tests/test_traffic_race.cpp` (`traffic_drag_race`,
`traffic_drag_crossing`), `tests/test_drag_camera.cpp`, `tests/test_drag_hud.cpp` (`drag_hud_model`, `drag_track_line`,
`drag_track_line_cars`), `tests/test_pause_results.cpp` (`pause_menu_drag_cameras`,
`pause_menu_drag_damage`), `tests/test_car_damage.cpp`.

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
  Ours has no trains yet, so no race gets there. Chunk 0x3b300 of the `TRACKB` files 1201, 1206, 1210, 1214 and 1301
  to 1304 has one entry for `TrainEngine` and five for train cars, `TrainCar` first (F). Only 1201 also names
  `TrainEngine` in two links of the road network (chunk 0x34122, +0x10), so a train probably runs only there (guess).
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

Gasgrenze 0.93 / 0.97 / 1.0 je Schwierigkeit (0x6b7c20), ab Hitze 0.7 kein Gas und kein Nitro (0x45ffb0).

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

## Abweichungen und eigene Regeln

- **Schaltfenster W** ist die Tabelle 0x6fff60 (Karte 3524, vier Leistungsklassen zu neun Gängen). Sie steht einmal
  in `drag::shift_window` (`physics/drag_shift.cpp`); Bewertung, Schaltlicht des Drags und Schaltlicht der übrigen
  Rennen (`hud/hud_formulas.cpp`) nehmen sie von dort. Vorher rechnete der Drag mit einer Näherung.
- **Spurfolger:** Lenkung auf einen Punkt der Spur voraus mit Gierdämpfung und Sockel gegen die Totzone der Lenkung.
- **Spuren** werden alle auf die Rennroute projiziert statt dem Pfad des Autos entlang gesucht. Ob ein Wechsel erlaubt
  ist, entscheidet ein Strahltest gegen die Wände statt der Verbotstabelle 0x6ee1e8 (Strecken 1206, 1214).
- **Opponents** search a way ahead over all lanes: walls, traffic where it will be when they get there, and rivals. A
  change of lane has a cost, and a rival beside them counts as staying in the lane, so nobody pushes. Without a gap they
  brake.
- **Gegner** halten an der Linie die Anfahrdrehzahl, gestreut wie ihre Schaltpunkte. Unter 8 m/s geben sie Vollgas (mit
  0.93 und Kupplungsfaktor 0.4 würgen GOLF und CIVIC ab). Im höchsten Gang bleiben sie knapp unter der Redline, sonst
  gehen auf der Meile die Motoren kaputt. Hängende Gegner werden wie im Straßenrennen zurückgesetzt.
- **Nadel:** Bogen von -45 bis +45 Grad um den Drehpunkt, an den Zifferblättern abgemessen. Die Wahl der Bilder
  `3RDPERSONDRAG_*` nach den Schwellen des runden Tachos ist gefolgert, ebenso die Farben des Schaltlichts.
- **HUD:** nur die nachgebauten Teile sind sichtbar.
- **Drag cameras** are an option, off as in the original: `drag_cameras` in `nfsu.ini`, the launcher, or "Drag Cameras" in
  the pause menu of a drag race. Left out because no key uses it: tangents between two camera keys (0x480310) and the
  check against walls (+7).
- **Track line** is an option, off as in the original: `drag_track_line`. Place, the plain thin line and the markers are
  our own: the player left of it, the others right of it, by their progress from start to finish.
- **Damage** (`drag_damage`): the pause menu keeps Shift Assist and Stability Control above the row, the original has only
  "Damage" there. That it is on by default is a guess, the start value was not found.
- **Hitze** bleibt über ein Zurücksetzen erhalten (im Spiel offen). Beim Zurücksetzen kommt das Auto auf seine Spur.
- Die Faktoren der Karriere hängen nur an "Karriere ja oder nein"; EventDesc +0x148 (Gasgrenze 0.93 auf vier Events)
  wird nicht gelesen.
- **Karriere:** Jeder Gegner fährt mit seinem Können aus dem Event (Schaltversätze, Nitro-Wartezeit). Wer mit Motor-
  oder Totalschaden ausscheidet, ist nicht im Ziel und hat die Etappe verloren.
- **Countdown:** Zusätzlich zur Startlinie hält die Fahrphysik jedes Auto über den Impuls (PhysicsMover 0x477e09,
  `module-dynamics.md`).

## Reliability of the opponents

Measured on 27.12.2026 without a picture: 432 runs, six tracks, no and medium traffic, three sets of cars, three
difficulties, career and three quick race grids, the player's car driven by the AI too. In one run a car was lost (1201
with traffic). No blown engine, no car stuck. Before the search for a way it was about 30 of 432. Causes: a thin post on 1214 at 843 m, ramps and a barrier at 880 to 1120 m, and cars that pushed each other sideways.

More seeds find a few more losses, all with traffic or cars side by side: 3 in 288 runs and 5 in 360.

The runs react to the precision of the maths: Direct3D sets the FPU to 24 bit (`gfx/device.cpp`). The drag cases set it
themselves, so that they do not depend on the order of the tests. `drag_ai_race` wants all four cars home on every track.

Tried and dropped: a line around the obstacles, computed while loading (commit 7e8f799).

## Offen

- Auf dem XP-Testrechner und gegen das Original ungeprüft: Zeiten, Spielgefühl des Spurwechsels, ob Motoren im höchsten
  Gang auch im Original so heiß werden. Von Hand gefahren ist noch niemand.
