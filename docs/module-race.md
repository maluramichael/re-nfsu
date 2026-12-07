# Paket race: Rennablauf, Streckendaten, KI-Fahrer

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

## API in Kürze

```cpp
// Daten
std::vector<TrackInfo> load_track_infos(const ChunkFile& globalb);      // 31 Zeilen
const TrackInfo* find_track(const std::vector<TrackInfo>&, int id);
TrackData load_track_data(const ChunkFile& trackb);                      // wirft bei fehlender Route
std::vector<CareerEvent> load_career_events(const ChunkFile& frontb);    // 116 Events

// Route
Route route(track, /*reverse*/ false);
RouteSample s = route.project(pos);      // s.distance, s.fraction, s.tangent, s.lateral, s.off_route
RouteSample p = route.at(distance, lateral);        // Polylinie, wie 0x443c90
RouteSample q = route.smooth_at(distance, lateral); // Catmull-Rom, für die KI-Linie

// Rennen
Race race(track, RaceConfig::for_track(info, laps, reverse), ground /* GroundSource* oder nullptr */);
std::vector<StartPose> grid = race.grid(n);
int i = race.add_racer("Spieler", true);
race.start();
race.update(dt, states);                 // states[i] je Teilnehmer, jedes Bild
for (const RaceEvent& e : race.take_events()) ...   // Countdown, Go, Checkpoint, LapCompleted, Finished,
                                                    // WrongWayOn/Off, Reset (mit Pose)
race.racer(i).display_lap(race.lap_target());       // "Runde x / n"
race.standings();                                   // Indizes nach Platz
race.request_reset(i, state);                       // Taste oder KI festgefahren

// KI
AiDriver ai(race.route(), settings, &track);        // track optional: weicht Rücksetzzonen aus
DriveControls c = ai.update(state, dt, race.state() == RaceState::Running);
```

`DriveControls::steer` ist über den Kurswinkel festgelegt: positiv vergrößert `atan2(y, x)` (gegen den Uhrzeigersinn von +z gesehen). Links und rechts sind absichtlich nicht benannt, weil die Händigkeit der Darstellung in dieser Engine noch nicht geprüft ist (`Mat4::look_at` ist linkshändig, die Welt z-oben). Test `race_ai_steer_sign` belegt die Richtung mit `KinematicCar`.

`race.retire(i, grund)` lässt einen Teilnehmer ausscheiden (Drag: 6 Motorschaden, 7 Totalschaden): er gilt als im Ziel, bekommt den letzten freien Platz, steht in der Rangfolge hinten, `RacerStatus::retired` trägt den Grund, Ereignis `RaceEventType::Retired`.

## Belegte Formatfakten

### Route 0x80034147 (TRACKB)

Container mit drei Kindern 0x34148, 0x34149, 0x3414a in dieser Reihenfolge (V `TrackPath__Parse` 0x4434d0, Disassembly: Größen werden durch 40, 20 und 180 geteilt).

| Feld | Bedeutung | Beleg |
|---|---|---|
| 0x34148 +1 u8 | Rundkurs | V 0x443920, 0x443d60; F: 1001..1008 = 1, 1102..1109 = 0, passt bei allen 16 Rennstrecken zu TrackInfo +0x69 (Test `race_all_tracks_load`) |
| +2 / +4 s16 | erster Knoten, Ende exklusiv | V 0x443630 |
| +6 s16 | Splinepunkte | V 0x4432a0 |
| +8 / +0x10 f32 | Strecke = t * (+0x10) + (+8) | V 0x443a10; F: in allen Dateien 0 und 1 |
| +0xc f32 | Länge in Metern | V 0x4432a0; F: 2910,5 (1006) bis 8236,1 m (1107) |
| 0x34149 +0/+4 f32 | x, y | V 0x443630 |
| +8 u8 | Index der Route | V 0x443920 |
| **+0xa/+0xc/+0xe s16** | weitere Nachbarknoten, -1 = keiner | **V 0x443a10** (Schleife über Versatz 10, 12, 14). Neu gegenüber track.md, dort "+9..+0x13 U" |
| **+0x10 f32** | Strecke ab Routenanfang in Metern | **V 0x4437e0** (liest Knoten +0x10 als Strecke und vergleicht mit einer Streckenangabe); F: steigt in allen 31 Dateien streng monoton. Neu gegenüber track.md |
| Abschlussknoten | Bei Rundkursen liegt nach `end` ein Knoten, der den ersten wiederholt und Strecke 0 trägt | F: TRACKB1001 Knoten 99 = Knoten 0 |

Das Streckenmaß der Knoten ist die Splinelänge, nicht die Polylinie (1001: 4410,57 m gegen 4398,3 m Sehnensumme). `Route` interpoliert linear zwischen den Knoten, übernimmt aber deren Strecke, damit Prozentwerte und Zonenstrecken zum Original passen.

Manager der Route: Der Lader 0x4441f0 übergibt `push 0x7372a0` an 0x4434d0, und 0x443450 schreibt +8 Anzahl Routen, +0xc Routen, +0x10 Anzahl Knoten, +0x14 Knoten, +0x18 Anzahl Zonen, +0x1c Zonen, ab +0x20 erste Zeile je Typ (V Disassembly). Die Basis ist also 0x7372a0, nicht 0x7372b0 wie in track.md; die Feldversätze dort stimmen. Zone_Find wird ebenfalls mit `ecx = 0x7372a0` gerufen (0x430e50).

### Zonen 0x3414a (0xb4 Byte)

| Feld | Bedeutung | Beleg |
|---|---|---|
| +0 s32 | Typ, Zeilen nach Typ sortiert | V 0x443450 (erste Zeile je Typ 0..10) |
| +4/+8 | Ziel x, y (Typ 3) | V 0x427ed0 |
| +0xc/+0x10 | Richtung | V 0x430e00 (Typ 1), 0x427ed0 (Typ 3) |
| +0x14 f32 | z-Grenze: 0 = immer, sonst nur, wenn das Auto tiefer ist | V 0x427ed0 (Disassembly 0x427ed9..0x427ef4) |
| +0x18 s8 | Auswahl: -1 = immer, sonst Vergleich mit `[0x78a2ec]` | V 0x443710 und 0x430e38. I: Fahrtrichtung, weil TRACKB1001 Zone 21/22 als Paar mit Auswahl 1/0 und Gegenrichtung vorliegt |
| +0x1c..+0x24 f32 | Strecken auf der Route (Mitte, Anfang, Ende) | I: passen in 1001 und 1102 genau zu den Knotenstrecken, an denen die Route vorbeiführt; 0x4435e0 spiegelt sie rückwärts |
| +0x28..+0x34 | Hüllrechteck | V 0x4436d0 |
| +0x38 / +0x3c | Eckenzahl, bis zu 8 xy-Paare | V 0x443752 |

Typen (V wenn nicht anders vermerkt): 0 keine Falschfahrt (0x430e9e), 1 Richtung ersetzt die Route (0x430ea4), 2 Zurücksetzen auf die Route (0x427f53 setzt car+0x87c, `Car__ServiceResetRequest` 0x4264d0 ruft dann `Player__ResetToRoute` 0x4314a0), 3 Zurücksetzen auf Ziel und Richtung (0x427efc), 10 Streaming (track.md). Typen 4, 5, 8, 9 werden hier nicht ausgewertet (U). Sowohl der Spieler (0x430e00, aus 0x430730) als auch KI-Rennfahrer prüfen die Rücksetzzonen (V 0x44b631 Typ 2, 0x44b64b Typ 3; die Auswahl kommt bei der KI aus dem virtuellen Aufruf +0x40 des Fahrers, Bedeutung U).

### Marker 0x34146 (0x30 Byte, ab 16-Byte-Grenze)

Zeilen beginnen an `(Kopf + 0x17) & ~0xf` (V 0x441ed0). +8 Namenshash, +0xc Ordnungszahl (Ganzzahl), +0x10 xyz, +0x20 u16 Winkel (race_setup.md, V 0x422580). Die Namen stehen in Speed.exe als Zeichenketten (V Abbild, Ladebefehle in 0x434810 und 0x422580):

| Name | Hash | Adresse der Zeichenkette | TRACKB1001 |
|---|---|---|---|
| ForwardStartingPosition | 0x8e55c895 | 0x6cae20 | 8 Plätze, 17,1 Grad |
| BackwardStartingPosition | 0x8f90f7bf | 0x6cae04 | 8 Plätze, 197,1 Grad |
| ForwardStartLine | 0x6a56b90a | 0x6ca560 | 1 |
| BackwardStartLine | 0xeec70374 | 0x6ca4fc | 1 |
| SplitTimeBoundary1 / 2 / 3 | 0xe5fae1cf / d0 / d1 | 0x6ca54c / 538 / 524 | 1 / 1 / 0 |
| ForwardFinishLine / BackwardFinishLine | 0xc96cd7fd / 0xdbe66fa7 | 0x6ca510 / 0x6ca4e8 | 0 (Sprints haben sie: 1102 Ziel bei 86,3 %, nicht beim Rückfallwert 97,5 %) |

Alle 20 Marker von 1001 haben einen dieser Namen (Test `race_markers_1001`). `MARKER_DIRECTION_AID` (0x431020) ist kein Positionsmarker, sondern der Name eines Solids (I: Richtungspfeil; Liste 0x743c70, `Solid_FindInAllLists`). Winkel: `atan2(y, x) = Winkel * 2pi / 65536`; die Startplätze von 1001 zeigen damit in beiden Richtungen höchstens 2,2 Grad neben die Routenrichtung, und auf allen 16 Rennstrecken führt die Fahrt ab Startplatz 1 in beiden Richtungen ins Ziel (`race_all_tracks_drive`).

### Streckenliste 0x34201 (GLOBALB, 0xfc Byte, 31 Zeilen)

| Feld | Bedeutung | Beleg |
|---|---|---|
| +0x00 char[0x20] | Name, "CT1 - Market St." | I (F) |
| +0x20 char[0x20] | "Location1\Track_1001" | I (F) |
| +0x40 char[8] | Region "L1RA" (STREAML1RA.BUN) | I (F, 0x4496a0 baut TRACKS\STREAM%s.BUN) |
| +0x48 char[0x20] | "Location1\RegionA" | I (F) |
| +0x69 u8 | offene Route (Sprint, Drag) | V 0x4b4ac5 schreibt `[0x78a318]`, 0x434810 wählt damit das Ziel |
| +0x6c s16 | Strecken-id | V 0x441fe0 |
| +0x74 u32 | 0x71 Rundkurs, 0x24 Sprint, 0x02 Drag, 0x08 Drift | U, roh übernommen |
| +0xa8 s16[8] | KI-Startsektion je Richtung und Fahrzeugklasse | V 0x435d30 (race_setup.md) |
| +0xc0 s8[8] | Verkehrsmenge | V traffic.md |
| +0xdc char[0x20] | Anzeigename | I (F) |

### Karriere 0x34a02 (FrontB, 0x14c Byte)

Feldtabelle aus Caliko06 `tools/re/events.py` und race_setup.md (V 0x5a2350, 0x4b5df0): +0 id, +8 Modus, +0x78 acht Etappen (u16 Strecke, u8 Runden, u8 Richtung), +0x98 Anzahl, +0xd4 drei Gegner zu 0x1c Byte, +0x128 Anzahl Gegner. Test: 116 Events, 142 Etappen, jede Strecken-id steht in der Streckenliste.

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
| Zurücksetzen | nächster Routenknoten, unter dem der Boden ab z = 99999 getroffen wird, Richtung = Route am Auto | V 0x4314a0 (Zweig ohne Straßennetz), 0x47c34f8d |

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

Da ein Mensch im Original die schweren Limits trotz Verkehr schaffen soll (Annahme), fehlt uns vermutlich Tempo. Karte 3474 hat PhysicsMover 0x4774a0 und alles Gerufene auf Anweisungsebene mit dem Nachbau verglichen (Liste und Adressen in `module-dynamics.md`). Gefunden und behoben: der Faktor 1.05 gilt bei keinem Auto (CarTypeInfo+0xd8 = 0), die Ruhedämpfung ist unter Gas aus (0x477729), Längskraftprojektion am gelenkten Rad (0x478570), Achsaufteilung beim Startimpuls (0x46e020), Rückschaltgrenze (0x46e5b0), Nitro-Moment aus 0x6fff34, Halten vor dem Start über den Impuls (0x477e09) und die Drift-Kupplung (0x461773). **Keine dieser Abweichungen macht das Auto schneller.** Anfahren etwas langsamer (SKYLINE mit Teilen 3,72 statt 3,57 s auf 60 mph), Kurvengriff und Bremsen praktisch gleich, die Rechnung für Event 7 von 110,5 auf 111,4 s. Offen und nicht eingebaut (Tabellenregel): die Beläge 12 bis 28 aus 0x6ef2f0; dort greift der Nachbau eher zu fest als zu schwach.

Der Antritt bleibt hinter dem geloggten Lauf aus Caliko06 `docs/re/accel.md` (nach 1 s 7,6 gegen 9,9 m/s). Die Kette Rad- und Motordrehträgheit, Kupplung, Haftzweig stimmt mit dem Code überein und kostet im 1. Gang rund 28 % des Radmoments; das Modell in accel.md, das den Lauf trifft, rechnet ohne Drehträgheit. Der Lauf ist kein Beleg für das ausgelieferte Spiel: accel.md Abschnitt 6 nennt den Referenzlauf des ausgelieferten Spiels (unter Wine) als ausstehend, und laut `feel_patch_plan.md` läuft der "Original mode" des Browser-Ports mit denselben Patches und ist nicht das ausgelieferte Spiel. Damit gibt es für keine der drei Größen (Antritt, Kurvengriff, Bremsen) eine belastbare Messung des Originals; Kurvengriff und Bremsen zählen in der Rechnung am meisten. Nicht noch einmal geprüft: Lenkgrenze und Lenkgeschwindigkeit (0x460a80, 0x460de0) und die Reihenfolge in 0x46abd0. Auf 1109 (rund 2200 m) wirft die Landung auf einer Rampe das Auto außerdem mit bis zu 17,6 m/s nach oben (ungeprüft, ob das Original das auch tut).

Test: `race_time_trials` (Standard Event 7; `NFSU_TEST_TIME_TRIALS=all` fährt alle sieben und gibt die Tabelle aus, rund 6 Minuten).

## Start (Karte 3508)

Auf 1003 vorwärts (erstes Rennen der Karriere) drehten sich nach LOS drei von vier Autos quer, fuhren rückwärts, meldeten Falschfahrt und wurden nach 8 s 30 m voraus zurückgesetzt. Der Fehler steckte schon in v0.1.0.

Ausgeschlossen: Startplätze und Blickrichtung (Marker 90,0 Grad, Route 90,0 Grad), Boden (alle Räder unten, Höhe ruhig), Halten im Countdown (0,2 km/h mit Handbremse), Startlinie (Startplätze bei 39,27 %, Linie bei 39,35 %, also 2,7 m davor, wie gewollt).

| Strecke | Ursache | Behebung |
|---|---|---|
| 1003 vorwärts | `Route::smooth_at` setzte den Kurvenparameter gleich dem Streckenanteil des Teilstücks. Auf dem 75 m langen Stück am Start zwischen kurzen Nachbarn läuft eine gleichmäßige Catmull-Rom-Kurve sehr ungleich schnell: Der Punkt lag 8 bis 12 m hinter `at()`. Bei 8 m Vorausschau lag der Zielpunkt der KI hinter dem Auto, die Lenkung stand schon im Countdown auf Anschlag. | `smooth_at` teilt jetzt nach Bogenlänge der Kurve auf (Tabelle mit 16 Stützstellen je Teilstück). Form der Kurve und Basis bleiben. Abstand in Fahrtrichtung zu `at()` vorher bis 16 m auf den Rundkursen, jetzt auf allen 16 Strecken höchstens 1,5 m. |
| 1008 rückwärts | `AiDriver::build_line` fand rund 560 m vor dem Start keinen vom vorigen Punkt erreichbaren freien Punkt und lief mit dem letzten Versatz (+40 m) auf Punkten ohne Boden weiter. Von dort ist nichts erreichbar, die Linie fing sich erst in einer Tasche hinter der Straßenwand und lag am Start 17 m neben der Fahrbahn. Die Autos fuhren nach LOS gegen die Wand. Ebenfalls schon vor der Karte. | In einer Sackgasse setzt `build_line` neu an der freien Stelle an, die der eigenen Spur am nächsten liegt (ohne Erreichbarkeit). |
| 1106 vorwärts | Feste Spuren +1,5 / -1,5 m: Je zwei Gegner teilten sich eine Spur, das Spielerauto mit `-autodrive` fuhr 1,5 m daneben. Nach LOS schoben sich die Nachbarn (über 170 Autokontakte in 5 s), das Spielerauto drehte sich bei 80 km/h und wurde zurückgesetzt. Trat erst nach der Behebung für 1003 auf; vorher ging der Start mit denselben Spuren ohne Zurücksetzen. | Jedes KI-Auto fährt auf der Spur seines Startplatzes (Abstand quer zur Route, höchstens 8 m). |

Alle drei Regeln sind eigene (die KI des Spiels fährt auf dem Straßennetz). Test `race_start_all_tracks`: 16 Strecken in beiden Richtungen mit vier Autos, je 5 s nach LOS mindestens 15 km/h und 10 m auf der Route vorwärts, in den ersten 10 s keine Falschfahrt und kein Zurücksetzen. Gemessen nach der Behebung: mindestens 24 km/h und 17 m (1008 vorwärts, enge Kurve nach dem Start), sonst meist 60 bis 100 km/h und 45 bis 75 m. Vorher scheiterten 1003 vorwärts und 1008 rückwärts. `route_smooth_follows_distance` prüft den Abstand von `smooth_at` zu `at()`. `NFSU_TEST_START_TRACE=1003` (oder `1003r`) gibt den Verlauf der ersten 20 s je Auto aus.

Nebenwirkungen (Vergleich mit dem vollen Testlauf davor): `race_sim_1001` Autokontakte 346 auf 5, Wandkontakte 938 auf 586, Spieler 199,9 auf 166,2 s; `race_sim_1102` Autokontakte 586 auf 172, Spieler 199,1 auf 147,9 s, Rücksetzungen zusammen 6 auf 8 (CIVIC 0 auf 4). Zeitfahrt Event 7 siehe dort. Kein Test prüft diese Werte.

Offen nach Karte 3508 (erledigt mit den Karten 3514 und 3522, Abschnitt "KI über ganze Rennen"): 1006 vorwärts kam keine KI ins Ziel, `build_line` lief auf 1008 rückwärts ohne Boden und nahm die oberste Fläche, ganze Rennen gab es nur für 1001 und 1102. Die Falschfahrt-Erkennung ist weiter nicht eigens untersucht.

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

Kosten: Die gemeinsame Linie braucht beim Laden eines Rennens 0,4 s (1008 rückwärts, gemessen) bis geschätzt 2 bis 3 s (1107, 8,2 km: 2,0 s gemessen mit 70 m Suchbreite, mit 100 m sind es 1,4-mal so viele Kandidaten, das Glätten überspringt seither unveränderte Punkte). Auf dem Entwicklungsrechner: `race_start_all_tracks` 33 statt 4 s, `career_all_stages_drive` 56 statt 26 s, `race_ai_finish_all_tracks` 87 s, der ganze Testlauf rund 340 bis 440 s statt rund 190 s (der Vergleichslauf ohne diese Karte lief mit funktionierendem Direct3D und anderem FPU-Zustand, die Zahlen sind nur ungefähr vergleichbar). Die Ladezeit auf XP-Testrechner (XP) ist nicht gemessen.

Der Prüffahrer der Zeitfahrten nutzt dieselbe `build_racing_line` und in seiner Strahlsuche `resolve_wall_contacts`. Die Höhe je Zustand ändert seine Linie dort, wo eine Ebene wechselte, die Regel für Wandkontakte unter dem Schwerpunkt seine Fahrten; die Zeiten in der Tabelle "Zeiten und Rechnung" sind damit nicht neu gemessen (`race_time_trials` besteht weiter).

Offen:
- Die meisten verbliebenen Rücksetzungen hat das Spielerauto (RX7 mit `-autodrive`, ohne Gummiband). Es pendelt bei 30 bis 120 km/h mit vollem Lenkeinschlag um die Linie und streift Wände (1107 bei (2236, -526), 1001 bei (1845, -757)). Mit FOCUS als Spielerauto sind es 3 statt 48 (vor der Gasregel, 53 Bit). Lenkung und Tempo der KI sind eigene Werte und nicht je Auto abgestimmt (das RX7 hat laut Messfahrt die höchste Querbeschleunigung, 12,3 m/s², liegt also wohl an Lenkwinkel und Lenkgeschwindigkeit).
- Über Lücken (Sprünge) findet `build_racing_line` keinen Anschluss und führt die Linie gerade weiter (1001 bei 3768 bis 3793 m, 1002 bei 3175 bis 3205 m, 1105 bei 2979 bis 3014 m). Ob die KI dort schnell genug für den Sprung ist, prüft nur das Ergebnis; zu langsame Autos fängt die Rücksetzzone vom Typ 3 darunter (wie im Original).
- Mit Verkehr prüft nur `traffic_race_sim` ganze Rennen (1001 und 1102, besteht); die übrigen Strecken sind mit Verkehr nicht gemessen (`NFSU_TEST_AI_TRAFFIC=2`, `NFSU_TEST_AI_SEED=n` fahren den Test mit Verkehr, die Grenzen gelten aber für Rennen ohne).
- `traffic_race_sim` besteht im vollen Testlauf, weil `race_time_trials` die FPU vorher auf 24 Bit stellt und nicht zurücksetzt. Einzeln in 53 Bit traf die KI auf 1102 21 Verkehrsautos (Grenze 18). Der Test sollte die FPU selbst festlegen und `race_time_trials` sie zurückstellen (Sache der Verkehrskarte 3457).
- Belegt gegen das Original ist nur der Zweig des Zurücksetzens. Die Linie selbst ist eine eigene Regel, die KI des Spiels fährt auf dem Straßennetz (0x34121/22).

## Abweichungen vom Original

- Route als Polylinie statt Spline (Basis 0x59c850 nicht nachgebaut). Für die KI gibt es zusätzlich `smooth_at` (Catmull-Rom mit der Basis von 0x59c850, nach Bogenlänge aufgeteilt, I).
- `RouteCursor` sucht wie 0x443a10 nur in der Nachbarschaft, fällt aber zusätzlich auf die globale Suche zurück, wenn der Treffer am Fensterrand liegt (das Spiel geht je Bild höchstens einen Knoten weiter).
- `reset_pose` überspringt Knoten in Rücksetzzonen (sonst folgt im Modell ohne Kollision sofort der nächste Reset).
- KI-Autos in `RaceSimulation` werden auf ihre eigene fahrbare Linie zurückgesetzt, nicht auf einen Routenknoten (Abschnitt "KI über ganze Rennen"). Das entspricht dem Zweig von 0x4314a0 mit Pfad (0x427f70), nur ist der Pfad hier die eigene Linie statt des Straßennetzes.
- Nach einem Reset ist der Teilnehmer 2 s gegen weitere Resets gesperrt, aus Zonen wie über `request_reset` (I aus 0x6b7b5c = 2.0, das 0x4314a0 in car+0x888 schreibt). `request_reset` meldet dann `false`.
- `AiDriver::wants_reset` gilt erst, wenn das Auto 1 s lang mehr als 20 m neben Route und eigener Linie ist (eigene Wahl; ohne Mindestdauer und Routenabstand würde ein Auto direkt nach dem Umsetzen in einer Ausweichstrecke sofort wieder als verloren gelten).
- Falschfahrt: Die Zusatzbedingung car+0x3cc < 4 beim ersten Auslösen (0x430f80) ist weggelassen, Bedeutung U.
- KI: eigene Fahrlogik (Vorausschaupunkt, Kurvengeschwindigkeit aus der Krümmung), nicht die Aktions-KI des Spiels (race_ai.md). Übernommen sind Rückwärts-Befreiung 1,3 s, Sperre 6 s und 20 m Verlustgrenze (ai_stuck.md).
- Zeitfahrten fahren als Sprint allein und ohne Restzeitanzeige (siehe oben, ebenso Lap Knock Out). Verkehr: `module-traffic.md`. Drift, Drag und Aufholhilfe: `module-drift.md`, `module-drag.md`, `rubber_band.h`.

## Tests (`tests/test_race.cpp`, alle bestanden)

`race_track_infos` (31 Strecken, +0x69), `race_all_tracks_load` (alle 31 TRACKB, Routen, Knotenstrecke, Zonen, Startaufstellung), `race_markers_1001` (Namen, Winkel, Startplätze hinter der Linie, Grenzen 0,25 / 35,90 / 66,43 %), `race_route_wrap_1001` (Länge 4410,57 m, stetig über Knoten 0, rückwärts), `race_laps_closed_1001` (Countdown, 2 Runden = 3 Überfahrten, Rundenzeit, Checkpoints 1 2 5 6 7 10), `race_backward_crossing_1001`, `race_jump_not_counted_1001` (25-%-Fenster), `race_sprint_synthetic` (Standardgrenzen 5 / 38 / 71 / 100, Rückfall-Aufstellung), `race_wrong_way_1001`, `race_ranking_1001`, `race_reset_pose_1001`, `race_ai_lost_reset_1001` (Meldung nach 1 s, Sperre, Ruhe nach dem Umsetzen), `race_ai_steer_sign`, `race_ai_lap_1001` (zwei KI-Autos, eine Runde), `race_all_tracks_drive` (16 Strecken, beide Richtungen, Fahrt auf der Route bis ins Ziel), `race_ai_all_tracks` (KI auf 16 Strecken mit Spur +1,5 oder -1,5 und `wants_reset` wie in der Integrationsnotiz verdrahtet, 80 bis 198 s je Rennen; je ein Zonen-Reset auf 1006 und 1107), `race_career_events`. In `tests/test_race_start.cpp`: `route_smooth_follows_distance`, `race_start_all_tracks` (Abschnitt "Start"). In `tests/test_race_ai_finish.cpp`: `race_ai_finish_all_tracks`, `race_ai_knockout_1003r` (Abschnitt "KI über ganze Rennen").

## Offene Punkte

- **Rücksetzzonen auf der Route.** Auf mehreren Strecken schneidet die Route Ecken von Typ-2-Zonen (bis 2 m neben der Sehne), auf TRACKB1102 liegt Knoten 12 und auf TRACKB1107 Knoten 54 mitten in einer. Der Code (0x430e00, 0x44b631, 0x427ed0) setzt jedes Auto zurück, das hineinfährt. Vermutung (I): Die Zonen liegen im Spiel hinter Absperrungen der Kollision, und Spieler wie KI (Straßennetz) fahren nicht über die Routenknoten. Prüfen, sobald die Kollision da ist. Bis dahin `RaceConfig::zone_resets = false` setzen oder die KI mit `&track` bauen (weicht bis 20 m aus; auf 1006 und 1107 bleibt je ein Reset).
- Bedeutung von `[0x78a2ec]` (Auswahl der Zonen beim Spieler) und des KI-Gegenstücks (virtueller Aufruf +0x40) ist nur aus den Daten erschlossen (Richtung).
- **KI auf 1003 rückwärts** (Lap Knock Out, Events 5 und 10): Vorher brauchte der Dritte 198 s für die erste Runde. Großteils dieselbe Ursache wie der Start auf 1003 vorwärts (`smooth_at` lag auf 1003 bis 16 m daneben). Gemessen am 07.12.2026 mit `-mode race -track 1003 -reverse -laps 1 -autodrive`: vor Karte 3508 48 Rücksetzungen, zwei Autos im Ziel (191 s und 329 s); danach drei Autos in 123 bis 132 s, der FOCUS hing auf Knoten 23 (876,4, 350,5). Behoben mit Karte 3514 (Abschnitt "KI über ganze Rennen"): alle vier in 105 bis 129 s.
- Zonentypen 4, 5, 8, 9; TrackInfo +0x68, +0x6a, +0x74, +0x7c..+0x98.
- Zeitmessung des Spiels (Ticks zu 0,25 ms, 0x6cca38) ist durch Sekunden ersetzt; Zwischenzeit-Vergleich mit Bestzeiten fehlt.
- Bodenhöhe: Ohne `GroundSource` behalten Startplätze die Markerhöhe und Rücksetzungen die Autohöhe. Die Route selbst ist eben (z = 0), daher kennt die KI keine Höhe.

## Integration in app/main.cpp

Benötigt nichts aus anderen Paketen außer optional einem `GroundSource` (Kollision) und später dem Fahrzeug. Die Chunk-IDs dieses Pakets stehen lokal in `track_data.cpp`; wer mag, verschiebt sie nach `chunk_ids.h`. `assets/track.h` (`load_track_path`) bleibt unberührt und kann nach der Integration entfallen, `TrackData::nodes` enthält dieselben Punkte.

```cpp
#include "assets/track_data.h"
#include "game/ai_driver.h"
#include "game/race.h"

// Einmal beim Laden der Strecke (opt.track = "1001"):
const std::vector<TrackInfo> tracks = load_track_infos(ChunkFile::load(path_join(opt.data_dir, "Global\\GLOBALB.BUN")));
const TrackInfo* info = find_track(tracks, std::atoi(opt.track.c_str()));
if (!info) throw std::runtime_error("Strecke " + opt.track + " fehlt in der Streckenliste");
const TrackData track = load_track_data(ChunkFile::load(path_join(opt.data_dir, info->trackb_path())));

RaceConfig config = RaceConfig::for_track(*info, /*laps*/ 2, /*reverse*/ false);
config.zone_resets = false;  // bis die Kollision Autos an Absperrungen aufhält
const GroundSource* ground = nullptr;  // später: Kollisionspaket
Race race(track, config, ground);

const int opponents = 3;
const std::vector<StartPose> grid = race.grid(1 + opponents);
const int player = race.add_racer("Spieler", true);
// Spielerauto auf grid[0] stellen (Fahrzeugpaket), Kurs = grid[0].heading.
std::vector<KinematicCar> ai_cars;  // Platzhalter, bis das Fahrzeugpaket Autos liefert
std::vector<AiDriver> ai;
for (int k = 1; k <= opponents; ++k) {
    race.add_racer("KI " + std::to_string(k), false);
    ai_cars.emplace_back(grid[k].position, grid[k].heading);
    AiSettings s;
    s.lane_offset = (k % 2 ? 1.5f : -1.5f);
    ai.emplace_back(race.route(), s, &track);
}
race.start();

// Jedes Bild:
std::vector<VehicleState> states;
states.push_back(player_state);  // aus dem Fahrzeugpaket: Position, Blickrichtung, Geschwindigkeit
for (const KinematicCar& c : ai_cars) states.push_back(c.state());
race.update(dt, states);
for (const RaceEvent& e : race.take_events()) {
    switch (e.type) {
    case RaceEventType::Countdown: log_line("Countdown %d", e.value); break;  // später HUD
    case RaceEventType::Go: break;  // Eingabe freigeben
    case RaceEventType::LapCompleted: log_line("%d: Runde %d in %.2f s", e.racer, e.value, e.time); break;
    case RaceEventType::Finished: log_line("%d: Platz %d nach %.2f s", e.racer, e.value, e.time); break;
    case RaceEventType::Reset:
        if (e.racer == player) { /* Spielerauto auf e.pose setzen, Geschwindigkeit 0 */ }
        else { ai_cars[e.racer - 1].place(e.pose.position, e.pose.heading); ai[e.racer - 1].notify_reset(); }
        break;
    default: break;
    }
}
const bool running = race.state() == RaceState::Running;
for (size_t k = 0; k < ai.size(); ++k) {
    const DriveControls c = ai[k].update(states[k + 1], dt, running);
    ai_cars[k].step(c, dt);  // später: Fahrzeugpaket bekommt c
    if (ai[k].wants_reset()) race.request_reset(int(k) + 1, states[k + 1]);
}
// HUD: race.racer(player).display_lap(race.lap_target()), .position, .wrong_way, race.race_time()
```

Hinweise: `Race` ist nicht kopierbar (die KI hält `race.route()`), also als lokale Variable oder per `std::unique_ptr` halten. `KinematicCar` hat keine Höhe; z der Startplätze bleibt erhalten. Der Spieler kann bis zum `Go`-Ereignis gesperrt werden (`race.state() != RaceState::Running`).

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
- **Autos und Strecken:** im Schnellrennen gesperrt, bis das belohnende Event gewonnen ist (0x5a1630, 0x5a16f0). Autos mit CarTypeInfo +0xc58 == 0 sind immer frei (0x4bc170). Mit geladenem Spielerprofil gelten die Sperren von Anfang an, ohne Profil (Testschalter) erst mit begonnener Karriere (`module-frontend.md`, Spielerprofile).

### Bildschirme

- `MU_UG_UndergroundMenu.fng`: Bargeld, RACE MAP, CUSTOMIZE, SAVE. RANKINGS, MAGAZINES und STATISTICS sind abgeblendet. Nach dem Finale sind auch RACE MAP, SAVE und CUSTOMIZE gesperrt, mit der Meldung 0xb0e803e8.
- `MU_UG_MapScreen.fng`: offene Events mit Rennart, Titel, Runden, Prozent fertig. Der Cursor steht auf einem offenen Safety Race.
- `MU_UG_EventBriefing.fng`: Beschreibung (bei Time-Trial mit Zeitlimit), drei Preisgelder, Auftraggeber mit Porträt (`+0x130` ist der Texturhash `HEAD_*`).
- CUSTOMIZE führt in die Garage (`module-garage.md`). Unter "Performance" liegt eine eigene Darstellung auf `MU_PerformanceStats.fng` (hoch/runter Pfad, links/rechts Stufe, Enter kauft oder baut ein). Das Original führt über Marke und Rückfrage.
- Nach dem Rennen: `PostRaceResults.fng`, im Turnier erst die Etappenwertung, dann die Gesamtwertung (0x49ab60, 0x49af90), danach `PostRaceMenu.fng` mit den Knöpfen aus 0x496240. Welcher Knopf anfangs gewählt ist, ist vermutet (Next Race, sonst Continue).

### Spielstand

Beim normalen Spielen je Spielerprofil `nfsu-profiles/profile-<Name>.txt` neben der Exe (`module-frontend.md`, Spielerprofile), ohne Profile `nfsu-career.txt`; eigenes Textformat mit Version und Prüfsumme (Status je Event, Bargeld, Auto, Schwierigkeit, gekaufte und eingebaute Teile). Stände aus Meilenstein 1 ohne Teile laden weiter. Nie im Ordner des Originals. `-career <datei>` nimmt eine andere Datei; im Hintergrundmodus ohne `-career` wird nichts gelesen oder geschrieben.

### Prüfen

- Tests: `career_oracle_run`, `career_playthrough` (Karrierelogik von einer neuen Karriere bis zum Finale auf allen drei Schwierigkeiten, 112 Events, 138 Etappen; die Rennergebnisse sind vorgegeben), `career_playthrough_with_losses`, `career_all_stages_drive` (alle 66 Kombinationen aus Strecke, Richtung und Rennart einmal gefahren), dazu `career_tournament_*`, `career_post_race_screens`, `career_opponent_presets`, `career_rewards_and_unlocks`, `career_locks_and_safety_race`, `career_shop_and_dialog_screens`, `career_hub_buttons`.
- Im Programm: `-testpilot -speed 8 -keys ...`. Der Prüfpilot fährt das Rennen, die Seiten nach dem Rennen laufen nach 2 s Spielzeit allein weiter, die Tastenfolge läuft im nächsten Menü weiter. Beim Driften verliert der Prüfpilot (er sammelt keine Punkte).
- Der Prüfpilot hat keine Fahrphysik. Er gleitet mit 55 m/s (198 km/h), im Drift mit höchstens 15 m/s (`RaceSimulation::kDriftPilotSpeed`, eigener Wert), und zeigt dazu Gang, Drehzahl und drehende Räder (`Vehicle::glide` mit `in_gear`). Vorher standen am Tacho 198 km/h bei Gang N und Leerlauf, und zwei Runden auf den 237 m von 1301 waren nach 9 s vorbei (Test `drift_test_pilot`). Die Route selbst ist richtig: 1301 bis 1308 haben je einen geschlossenen Pfad von 237 bis 1227 m auf der Bodenfläche der Strecke.

### Speed-Modus zum Iterieren (`app/career_direct`)

- `-event-id <n>`: Karriererennen n ohne Menü mit Spielstand aus `-career` und `-difficulty` (auch wenn es noch nicht offen ist). Alle Etappen, Ergebnis verbuchen und speichern, dann Programmende. Ohne `-testpilot` fährt man selbst, mit Pausemenü und den Knöpfen nach dem Rennen.
- `-autocareer <anzahl>`: bis zu so viele Events nacheinander in der Reihenfolge von `Career::next_event` (offenes Safety Race zuerst, sonst das kleinste offene; Teile für Turniere werden gekauft). Je Event eine Logzeile, am Ende eine Zusammenfassung. Der Lauf endet auch, wenn nichts mehr fahrbar ist oder dasselbe Event zweimal verloren ging.
- Mit `-testpilot` gelten Drag-, Drift- und Zeitfahr-Etappen, die der Prüfpilot nicht gewinnt, als Sieg. Im Log steht dann "als Sieg gewertet" mit dem gefahrenen Ergebnis. Das ist nur eine Prüfhilfe, ohne `-testpilot` oder ohne `-autocareer` passiert es nie.
- Beide Schalter verlangen `-career`, damit nie der echte Spielstand beschrieben wird.
- Unbeaufsichtigte Läufe brauchen `-testpilot`: ohne ihn fährt niemand, und `-autocareer` wertet jedes Rennen erst nach 900 s Rennzeit.
- Beispiel: `nfsu.exe -autocareer 20 -testpilot -turbo -speed 8 -career .local/auto.txt`. Story-Filme laufen in beiden Fällen nicht.
- Gemessen am 07.12.2026 (Schwierigkeit 1, Beispielzeile oben mit 300): 112 Events bis zum Finale in 8 Minuten, kein Hänger, keine Niederlage. 28 Events nur als Sieg gewertet: alle 19 Drift-Events (21 Etappen), der Prüfpilot driftet nicht und wird Letzter, und 9 der 23 Drag-Events (10 Etappen), in denen Gegner die Meile schneller fahren als er (rund 29,4 s). Zeitfahrten und Knock Out gewinnt er selbst. Das belegt, dass die Karriere nicht bricht, nicht dass die Rennen für Menschen passend schwer sind.

### Bewusste Abweichungen und offen

- Kein Prolog; neue Karriere über den Überspring-Pfad des Originals. Die Story-Filme vor dem ersten Rennen eines Events und nach Sieg oder Niederlage laufen (`app/movie_mode`, `module-movies.md`).
- Time-Trial fährt als Sprint allein.
- Rufsterne der Turniere (`+0x18`) werden nicht geprüft: Ruf entsteht nur aus Optikteilen (0x5a05b0), und die Rechnung braucht die Exe-Tabelle 0x6ee3d8 (16 Zeilen zu 3 Werten, über der Tabellenregel, nur mit Freigabe).
- Keine Vinyls und Aufkleber (`module-garage.md`), keine Junkman-Teile (Stufe 4, Wahlbildschirm `MU_UG_JunkmanGiveth.fng`), keine Samantha-, Magazin- und Belohnungsbildschirme. "Collect Reward" führt wie "Continue" in den Knotenpunkt.
- Feste Gegnerwertungen 7, 8, 9 (10 Gegnerzeilen) und die Aggressionsklasse wirken nicht; alle Gegner fahren mit den Stufen des Spielers.
- Safety Races behalten die Gegner-Skills aus den Daten (das Original überschreibt sie).
- Kein Autotausch, nur ein Karriereauto. Rankings, Magazine und Statistik fehlen.
- **Offen und das größte Risiko für den Durchlauf:** ob ein Mensch die Zeitlimits mit unserer Physik schafft. Zahlen und Stand im Abschnitt "Zeitfahrten".
- Die KI blieb auf den Sprintstrecken 1102, 1104, 1106, 1107 und 1109 hängen (Route neben der Straße). Seit Karte 3514 fährt sie auf einer Linie aus den Kollisionsdaten und kommt auf allen Strecken an (Abschnitt "KI über ganze Rennen"); mit Verkehr nicht gemessen.
