# Modul camera: Kamera im Rennen nach Speed.exe

Runde 2. Auftrag: Kamera exakt wie das Original. Quellen: Ghidra-Dekompilat im Caliko06-Klon (`census/ghidra/decomp_*.c`, Namen `census/names_camera.tsv`), Notizen `docs/re/camera*.md` dort, und eigener Maschinencode-Abgleich mit capstone auf dem Abbild der eigenen Installation (Datei-Offset = Adresse - 0x400000). Konstanten stehen mit Adresse im Code. Datenadressen in `.data` liegen in Caliko06s Dekompilat um 8 oder 0x10 höher als im Abbild (Beispiel: Ghidra `0x78a345` = Abbild `0x78a335`, `0x73b220` = `0x73b210`); Code und `.rdata` stimmen überein.

## Dateien

| Datei | Inhalt | Original |
|---|---|---|
| `engine/scene/camera_math.*` | Winkel in 1/65536, Kurven, Kamera-Spalte der Oberflächentabelle; das Fahrbahnrauschen `0x441d80` liegt in `physics/surface_table` | `0x564b10`, `0x564db0`, `0x583f20`, `0x574b70`, `0x6ef2d0` |
| `engine/scene/camera_cubic.*` | kubischer Nachführer, Zeiten je Ansicht, Mittelwert über 4 Bilder | `0x593d40`, `0x4831c0`, `0x42ad10`, `0x48ead0`/`0x48ad90` mit `0x705c70`, `0x48eb70`/`0x48ec00` |
| `engine/scene/camera_cubic_mover.*` | Verfolger-, Hauben-, Stoßstangenkamera | `CubicCameraMover` ctor `0x48afd0`, Update `0x48bcb0`, SetDesired `0x48b8c0`, `0x48b530`, `0x48b7a0`, `0x48b410`, `0x483370`, `0x483430`, `0x483b90`/`0x4838e0`/`0x441030`, Übernahme `0x483e30`/`0x483ea0`/`0x483fb0` |
| `engine/scene/camera_shake.*` | Kamerastoß bei harten Schlägen, Shake-Daten 0x34492 | `0x575200`, `0x574eb0`, `0x575040`, `0x574e60`, Lader `0x47dcd0` |
| `engine/scene/camera_jump.*` | Sprung- und Crashkamera, Flugvorhersage, Zeitlupe | `0x426930`, `0x429cf0`, `0x42da40`, `0x42ddc0`, `0x465d00` |
| `engine/scene/camera_view.*` | Ausgabe einer Ansicht, Projektion des Spiels | `0x40dd00`, Kamera-Objekt `+0xbc/+0xc0/+0xc4` |
| `engine/scene/camera_target.h` | Eingaben vom Auto (Offsets `car+0x..`) | |
| `engine/scene/chase_camera.*` | Fassade für die App: setzt alles zusammen, Ansicht wechseln `0x42e020`, Rückblick | |
| `tests/test_camera.cpp` | 13 Fälle gegen Werte aus Abbild und Dekompilat, einer davon eine echte Fahrt auf 1001 | |

## Exakt wie im Original

Die Standardkamera ist `CubicCameraMover` (Typ 0x11): `0x42c670` wählt `([0x700aa4] != 0) ? 0x11 : 1`, das Byte ist im Abbild 1.

**Feder und Dämpfer.** Jede Größe (Sichtfeld, Auge xyz, Blickpunkt xyz, Blickrichtung xyz) läuft über einen kubischen Nachführer (`0x593d40`). Jedes Bild legt er eine Hermite-Kurve vom jetzigen Wert und der jetzigen Steigung zum Ziel (Steigung 0) und geht `dt / Dauer` darauf weiter (`+0x2e = 1` an allen Achsen, Endzeit 10.0 `0x6b6e24`). Das ergibt das weiche, leicht nachschwingende Folgen. Die Dauern kommen aus `tTable<CubicPovData>` `0x705c70`, ausgewertet bei 0.5 (`0x6b6e28`), also das Mittel der beiden Einträge (`0x48ad90`):

| Ansicht | Auge | Blickpunkt | Sichtfeld | Blickrichtung x/y/z | Rauschfaktor | Daten |
|---|---|---|---|---|---|---|
| 0 fern | 1.0 s | 0.35 s | 0.75 s | 0.3 / 0.3 / 0.55 s | 150 | `0x6fbf30` |
| 1 nah | 1.0 s | 0.35 s | 0.75 s | 0.3 / 0.3 / 0.5 s | 100 | `0x6fc130` |
| 2 Haube | 0 | 0 | 0.75 s | 0 | 50 | `0x6fc230` |
| 3 Stoßstange | 0 | 0 | 0.75 s | 0 | 40 | `0x6fc330` |
| 4 hoch | wie 0 | | | | | `0x6fc030` |

**Nachziehen beim Beschleunigen und Bremsen.** Die Beschleunigung des Autos `car+0x80 = (v - v_vorher) / dt` (`0x426930`) geht in einen Mittelwert über 4 Bilder (`0x48eb70`, `0x48ec00`), wird in den Kamerarahmen gedreht und mit v1 bzw. v4 der Tabelle multipliziert: Ansicht 0 Auge `-0.15 * a_längs`, geklemmt auf `-1.5 .. +1.25` m, Blickpunkt `-0.06 * a_längs`, geklemmt `-1.25 .. +1.25` (Ansicht 1: `-0.125`, `-1.25 .. +1.0`). Beim Gasgeben fällt die Kamera zurück, beim Bremsen rückt sie heran.

**Nachziehen in Kurven.** Die Blickrichtung (`0x48b530`) mischt Fahrzeugachse und Fahrtrichtung über die Kurve `0x705b20` (8 m/s: 0, 13 m/s: 1), Gewicht der Fahrtrichtung `f` (einfach, nicht `f²` wie in Caliko06s camera_speed.md). Rückwärts wird die Geschwindigkeit an der Achse gespiegelt (`-2.0`, `0x6ccc08`). Diese Richtung läuft über die Nachführer mit 0.3 s, daraus baut `0x48b7a0` den Kamerarahmen (vorn = Richtung, quer = oben x vorn, nicht normiert). Ergebnis: In der Kurve hängt der Blick nach, das Auge liegt kurveninnen, das Auto wandert im Bild nach außen (Test `camera_chase_smooth_fixed_step`: 0.48 m bei 25 m/s auf 60 m Radius).

**Höhe und Abstand je Ansicht.** Zeilen aus CarTypeInfo (`Datensatz+0xb60`, `FindCameraRow 0x47d680`, nicht gefunden: Ansicht 0). Verfolger (0, 1, 4): Auge = Rahmen * (Abstand, seitlich, Höhe), Blickpunkt über dem Auto in Höhe `Abstand * tan(Neigung) + Höhe`. Fest (2, 3): Rahmen = Auto, Blickpunkt 1 m vor dem Auge und um `tan(Neigung)` tiefer, Oben = Auto-oben. Neigung = Zeilenwort + `ftol(Fahrbahnrauschen * Rauschfaktor)` (`0x441d80`, Oberflächentabelle `0x6ef2d0`: Straßen 0, Erde 0.05, Kopfstein 0.048 bei Frequenz 3).

**Ansicht wechseln.** `Player::CyclePOV 0x42e020`: vier Plätze aus den Optionen, im Abbild `0x758928` = 0, 1, 2, 4; der vierte Platz nur mit `[0x78a345]` oder `[0x7361a4]`, Code 3 wird zu 0. Im Spiel also fern -> nah -> Haube -> fern. Wechsel innerhalb der Verfolgeransichten gleiten über die Zeiten, Wechsel zwischen Verfolger und fest springen (`0x48b410`, `mover+0x46`).

**Sichtfeld.** Ziel ist allein die Tabelle `0x6fbdf4` (u16: `0x32dc` für 0, 1, 4; `0x4000` für 2, 3), gleitend über 0.75 s. Ein Sichtfeld abhängig vom Tempo gibt es nicht (`0x48bbed`; auch `0x489690` und `0x48b8c0` lesen das Tempo nur für die Blickkurve). Projektion `0x40dd00`: Halbwinkel waagrecht `ftol(fov * 1.1 / 2)`, senkrecht `ftol(fov * (h/w) * 1.21 / 2)`. Bei 4:3 sind das 78.7 x 64.9 Grad für die Verfolger und 99 x 81.7 Grad für die Haube. Das waagrechte Feld hängt nicht vom Seitenverhältnis ab. Nahe Ebene 0.5, Ansicht 3: 0.4 (`0x6fbf1c`).

**In der Luft.** Solange mehr als ein Rad am Boden ist, merkt sich der Mover die Uhr (`mover+0x4c`). In der Luft fällt die Neigung der Blickrichtung über 2 s auf 0 (`(Uhr - Stempel) * 0.00025 / 2`). Caliko06s Notiz "nach einem Kameraschnitt" ist damit genauer: der Stempel wird bei Bodenkontakt jedes Bild erneuert.

**Crash.** Mit `car+0x38` (verunfallt) und höchstens 2 Rädern am Boden: Zeile * 1.3 (`0x6b6eb0`), Augendauer / 1.3, Blickrichtung bleibt stehen.

**Rückblick.** Ereignis 0x76 setzt `mover+0x45` solange gehalten (`0x431ad8` -> vtable+0x14 `0x483370`); das Update spiegelt x und y von Auge und Blickpunkt im Rahmen, ohne Übergang.

**Wände.** Nur in den Verfolgeransichten (`0x48c1b5`): Strecke Auto -> Auge, Auge 0.01 vor das erste Polygon (`0x441030`), dann bis zu 3 Durchgänge Herausschieben auf 0.7 m Abstand (`0x4838e0`, `0x6b6c98`/`0x6b6c88`): ein Polygon zählt nur, wenn das Auge senkrecht über seiner Fläche liegt (PointInShaft `0x440200`) und der Ebenenabstand in [0, 0.7) ist, geschoben wird längs der Polygonnormale. Polygone von Glas, Pflanzen, Pfosten, Gittern, Autos usw. werden übergangen (Byte `+0xd` der Oberflächentabelle), zuletzt Mindestabstand zum Auto.

**Projektion geprüft.** Die Faktoren 1.1 und 1.21 gelten nur für Ansichten mit `[view+4]` in {1, 2, 4, 5} (`0x40dde0`). Die Ansichtstabelle `0x740450 + i * 0x60` (Basis-ctor `0x4834e0`) hat in beiden Abbildern `[view+4] = i`; die Spieleransicht ist 1 (im Abbild 2 aktiv, `+8 = 1`), also gelten die Faktoren.

**Kamerastoß.** `MaybeCameraShake 0x575200` je Bild mit der Beschleunigung, gewichtet (0.7, 0.5, 2.0): ab 250 bis 600 Stärke 0.08..0.16, Dauer 0.3..0.7 s, nur wenn stärker als der laufende; in der Landeansicht 0.8 / 1.2. Ablauf `0x574eb0`, Hüllkurve `0x6f1390`. Anwendung `0x575040` aus dem Update: Takt 17 je Dauer, bei ungeradem Takt 0, Drehung um die Kamera-x mit `-1200 * (y + z)` und um y mit `2000 * x` (1/65536), nur bei Zeitfaktor >= 1.

**Sprung- und Crashkamera.** Auslöser, Gates, Kurven und Zeiten wie `0x426930`: Test alle 8 Bilder, kein Rad am Boden, Tempo über 27.4 m/s (Stufe 0x80), Vorhersage 2.24 s, Start ab 1.5 m Höhe und 1.5 s Flug; Zeitlupe 0.4 für 8 s, Sperre 5 s je Modus, Ende beim ersten Bodenkontakt (im Crash: 4 Räder und 0.5 s), Wechsel in die Landeansicht nach der halben Flugzeit. Crashkamera ab Stoß 35 gegen ein Auto (`0x465d00`), verunfallt ab 30.

**Nach dem Zurücksetzen.** `cut()` legt den Verfolger neu an wie der ctor `0x48afd0` ohne Vorgänger: alles springt ans Ziel. Nach der Sprungkamera übernimmt der neue Verfolger Auge, Blickpunkt und deren Geschwindigkeit der vorigen Ansicht (`0x483ea0`, `0x483fb0`) und springt nur, wenn das Auge mehr als 20 m vom Ziel liegt (`0x6b6e20`).

## Bewusste Abweichungen und Vermutetes

| Punkt | Hier | Original | Grund |
|---|---|---|---|
| Standpunkt der Sprungkamera | Route 75 m voraus (sonst 55, 35 m, dann Straßenmitte), 2 m vor der Wand quer zur Route, ohne Wand 8 m neben der Mitte, Boden + 1 m; Sicht gegen die ganze Kollision (Wände, Decken, Fahrbahnen) auf dem vorhergesagten Flug alle 0,2 s bis zur ersten Wand im Flugweg, nicht steiler als 45 Grad; ohne freien Standpunkt startet die Sonderkamera nicht, und wird das Auto während der Aufnahme verdeckt, endet sie. Dächer und Requisiten ohne Kollision findet eine Occlusion-Query auf ein Rechteck knapp vor dem Auto (`visible_share`): unter 60 % sichtbar endet die Sonderkamera noch im selben Bild: es wird mit der Verfolgerkamera neu gezeichnet (`ChaseCamera::drop_jump`), sonst blitzt das verdeckte Bild auf (Testfälle `camera_jump_abort`, `camera_jump_sight`, `camera_jump_flights`, `gfx_visible_share`) | Straßenrand +-2 m eines Routenknotens rund 75 m voraus (`0x42c6d0` Fall 0xf, Knotenbreiten über vtable `0x6c8f5c`); Sichtlinie muss in der Straße bleiben (`0x457300`, `0x457180`), sonst andere Seite ungeprüft (`0x42cf12`) | Straßenbreiten der Routenknoten sind nicht geladen; ungeprüft landete die Kamera hinter Mauern (#3993) |
| Sichtfeld der Sprungkamera | `2 * atan2(Abstand, 0.25 * 30 m)` | `0x485c00` mit Spline- und Federmodell des TrackCarCameraMover | Datenquelle von `local_70` nicht verfolgt |
| Landeansicht (Mover 0x10) | gleicher Standpunkt, beim Wechsel neu gesetzt | eigener Mover | wie oben |
| Flugvorhersage | Struktur und Konstanten belegt; Zeitversatz bei Start in der Luft (`fStack_84`) nicht übernommen | `0x429cf0` | Ghidra-Ausgabe an der Stelle widersprüchlich |
| Crash-Zustand zurück | nach 0.5 s auf allen 4 Rädern | Schreiber von `car+0x38 = 0` nicht gesucht | |
| Vorzeichen des Kamerastoßes | Ansichtsraum mit y oben | Spielansicht hat y unten (Projektion `m11` negativ) | Richtung des Nickens kann umgekehrt sein |
| Rahmenursprung | Autoposition | `car+0x50` (vermutet Übersetzung der Weltmatrix ab `car+0x20`) | |
| Mindestabstand zum Auto | halbe Länge aus CarTypeInfo + 0.7 | `max(|info+0x100|, |info+0xf0|) + 0.7` über `car+0x3c` | Struktur hinter `car+0x3c` nicht gelesen |
| Wandprüfung | `TrackCollision::sweep` und `sphere_contacts` | Polygon-Schacht `0x440200` | eigene Kollisionsabfragen |
| Reihenfolge Stoß/Wand | Wand vor dem Look-at, Stoß danach | Stoß, dann Wand mit Neuaufbau des Look-at | nur reine Drehung, Unterschied vernachlässigbar |
| Sinus | `std::sin` | Taylorreihe `0x564b10` | Fehler unter 1e-6 |
| Senkrechte Geschwindigkeit | `chase_target_of` markiert `velocity` als waagrecht, die Kamera ergänzt z aus der Höhenänderung je Bild | `car+0x70` ist dreidimensional | `Vehicle::velocity()` ist waagrecht (`vertical_speed_` getrennt). Ohne z blieb der Kamerarahmen bergab waagrecht, das Auge lag unter der Straße und die Wandprüfung zog es jedes Bild ans Auto (Ruck bis 1.4 m auf 1001 bei 59..61 s) |

**Kamerarauschen `Camera::ApplyNoise 0x483640`.** Läuft im Original jedes Bild, ist im Rennen aber stumm: Die Parametertabelle `0x6b6eb8` hat an Index 16 den Faktor 0.0, alle Amplituden (`0x47d840`: `p16 * p17 * p[8..15]`) sind damit 0. Nur mit `[0x78a334]` oder `[0x7361a0]` nimmt das Spiel `0x6b6f08` (Faktor 1.0). Nicht nachgebaut.

**CameraShakePresets 0x34492** ("ShakeA1".."ShakeC2", `Global/INGAMEB.BUN`): geladen und getestet (9 Datensätze, Arten 1/2/3, Raten 3/4/5, 10 bis 32 Proben). Im Original liest sie nur `FindRandomCameraShake 0x47e080`, dessen einziger Aufrufer der `DemoCameraCoordinator 0x47e300` ist (Vorführ- und Wiederholungskameras). Die Rennkamera verwendet sie nicht, deshalb hier nur der Lader.

## Own car in the views inside it

In views 2 and 3 the mover writes the followed car into `camera+0x280` (`0x48bcb0`), views 0, 1, 4 and the other movers clear it. The race car list of the player view (`0x571050`) and of the road reflection (`0x570db0`, same camera object `0x78d270`) skip that car, body and shadow (the shadow is part of `CarRenderInfo::Render 0x56dc30`). The engine asks `ChaseCamera::inside_car()`.

## Drag cameras

`engine/scene/drag_camera.h/.cpp`, an option of the drag race, off as in the original: [module-drag.md](module-drag.md), 6b. `ChaseCamera` asks it first; where the track has no camera key, the normal mover goes on after a cut.

## Rear view mirror

`engine/scene/rear_view.h/.cpp`, drawn by `RaceSession::draw_mirror` (`app/race_mode.cpp`).

| What | Value | Original |
|---|---|---|
| Camera | eye 0.5 m above the car origin, looking straight back, up = car up | `RearViewMirrorCameraMover::Update 0x485300` |
| Projection | field of view `0x4e20`, target aspect 0.25, near 0.75, far 192, none of the 1.1 and 1.21 factors | `0x40dd00`, view 3 |
| Target | 256 x 64, cleared to opaque black, no sky | `0x71aaa0`, `0x409580` |
| Contents | world with view flags `0x1038` (reverse `0x1034`, detail level 5 only), every car but the player's, particles, light glows, lamp flares | `0x409768`, `0x53e290`, `0x5710a4` |
| Frame | texture `RVM` over the picture, then `RVM_MASK` into the alpha channel only (both from `Global/INGAMEB.BUN`). Both are drawn by world.efx, which doubles colour and alpha: that makes the thin blue frame visible | `0x409800`, `0x409180` |
| On screen | (200, 15) to (440, 95) of 640 x 480, mirrored left to right, before the HUD | `0x409eff` |
| Shown when | the option is on, the camera is inside the car (view 2 or 3), no look back, no jump camera, no drift, the race not over | `0x42e620` (HUD bit `0x1000`), `0x408410` |
| Option | pause menu, Display, "Rearview Mirror" (only with the bumper camera), off by default; `hud_mirror` in nfsu.ini | `0x4c1ed0`, `0x4bf580`, byte `0x78a3e4` |

Not reproduced: the camera shake on the mirror camera (`0x575040`). The HUD here is 4:3 and centred, so on a wide screen the mirror is narrower than in the original, which stretches it. Tests: `rear_view_rules_and_camera`, `rear_view_image` (`NFSU_SHOT_DIR=<folder>` saves the picture), the row in `pause_menu_flow`.

## Offen

- TrackCarCameraMover `0x485c00` (Spline durch die Strecke, Federkraft `0x485b90`, Sichtfeld aus der Entfernung) und die Knotenwahl in `0x42c6d0` Fall 0xf/0x10 für einen exakten Standpunkt der Sprungkamera.
- `Camera::ApplyNoise` für Wiederholungen (Tabelle `0x6b6f08`, fraktales Rauschen `0x47d780`/`0x47d6c0`).
- DriveCameraMover (Typ 1, `0x489690`) als Rückfall, falls `[0x700aa4]` 0 wäre; im ausgelieferten Spiel nicht aktiv.
- Zweiter Zeilensatz (`Datensatz+0xbb0`, wenn `[0x7364a0] == 3`).

## Echte Fahrt auf 1001 (Test `camera_race_sim_1001`)

RaceSimulation ohne Grafik, Spieler per KI, 150 s bei dt = 1/60, Kamera mit Streckenkollision:

| Messung | Ergebnis |
|---|---|
| Sprungkamera | 0 Starts (1001 hat keinen Sprung, kein Bild ohne Bodenkontakt) |
| Kamerastöße | 12 in 150 s, Stärke 0.09..0.16 |
| zweite Differenz Auge minus Auto | höchstens 0.081 m, 37 Bilder über 5 cm; ohne Wandprüfung gleich |

Die Kamerastöße kommen von senkrechten Beschleunigungsspitzen der Bodenführung in `Vehicle` (Gewicht 2.0 auf z, Schwelle 250): `vertical_speed_ = (Ziel - z) / dt` beim Aufsetzen. Ob das Original auf derselben Strecke ähnlich oft stößt, ist nicht gemessen.

## Prüfung

- `tests/test_camera.cpp`: Hermite-Schritte gegen Handrechnung, alle Tabellenwerte je Ansicht, Mittelwert, Blick- und Sprungkurven, Fahrbahnrauschen, Projektionswinkel 7161/5907, Ruhelage hinter dem Auto, Beschleunigungsversatz -6.4 und Klemmung +1.25, Crash * 1.3, Nivellierung in der Luft, kein Ruckeln bei festem dt (zweite Differenz 0.0029 m = reine Kreisbewegung), Ansichtswechsel, Rückblick, Haube, Kamerastoß (Schwellen, Takt, Hüllkurve, Landeansicht), Shake-Daten aus INGAMEB.BUN, Flugvorhersage und Sprungkamera bis zum Aufsetzen.
- `tests/test_vehicle.cpp` `chase_camera_follow`: Erwartungen auf die Projektion des Spiels (64.89 und 81.67 Grad senkrecht bei 4:3) und das Nachziehen beim Beschleunigen angepasst.
- Bilder: `runde2-camera-v2-race-*.png` (`nfsu.exe -mode race -autodrive -shot-at 10/16/22/60`, 60 s ist das Gefälle von 1001), erste Fassung ohne z-Geschwindigkeit `runde2-camera-race-*.png`.
