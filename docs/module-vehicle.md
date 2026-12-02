# Modul vehicle: Fahrphysik, Steuerung, Verfolgerkamera

> Runde 2: Die Fahrphysik (Federung, Radlast, Raddrehung, Motor, Kupplung, Automatik, Lenkung) ist jetzt nach dem Original nachgebaut, siehe `docs/module-dynamics.md`. Die Abschnitte "Vermutet" und "Messwerte" unten beschreiben das alte eigene Modell; Datenformat, Tastatur und Kamera gelten weiter.

Meilenstein 3/4. Das Paket liefert das fahrbare Spielerauto: Fahrzeugdaten aus `GLOBALB.BUN`, Fahrphysik nach dem PhysicsMover von `Speed.exe`, Tastatureingabe mit der Originalbelegung und die Verfolgerkamera. `app/main.cpp` ist nicht verdrahtet, siehe Integrationsnotiz am Ende.

Kennzeichnung wie in den übrigen Notizen: **belegt** heißt, die Aussage steht in Caliko06-Notizen und wurde in den Daten oder im Abbild nachgelesen (Adresse genannt). **Vermutet** heißt, eigenes Modell oder eigene Deutung ohne Beleg.

## Was das Modul kann

- Liest alle 35 CarTypeInfo-Datensätze (20 Tuner, 15 Verkehrsautos) mit Rädern, Reifen, Masse, Trägheit, Motor, Getriebe, Bremsen, Luftwiderstand, Hinterachshilfe, Gierbegrenzung und den Kamerazeilen.
- Fährt ein Auto auf jeder `GroundSource`: Motor mit Drehmomentkurve, Motorbremse, Drehzahlbegrenzer, Getriebe mit Schaltpunkten wie das Original, Kupplungszeiten, Automatik mit Rückwärtsgang, manuelles Schalten, Bremsen mit Blockieren, Handbremse, Reifen mit den Seitenkrafttabellen aus dem Abbild, Reibkreis, Radschlupf (Durchdrehen, Blockieren), Lastverlagerung, Hangabtrieb, Sprünge und Landungen, vorläufige Wände.
- Tastatur mit der Belegung aus der DirectInput-Aktionstabelle des Spiels; Schnittstelle `InputSource`, damit DirectInput 8 als weitere Quelle dazukommt.
- Verfolgerkamera mit den Zeilen je Auto (fern, nah, hoch, Haube, Stoßstange), dem FOV aus der Tabelle des Spiels, der Blickmischung zwischen Fahrzeugachse und Fahrtrichtung und der Nivellierung nach einem Schnitt.
- Fester innerer Teilschritt von 1/240 s. Gleiche Eingaben und gleiches `dt` ergeben bitgleiche Läufe (Test `vehicle_deterministic`).

## Dateien und API

| Datei | Inhalt |
|---|---|
| `engine/physics/car_info.h/.cpp` | `CarInfo`, `load_car_infos(ChunkFile)`, `find_car_info(cars, "RX7")` |
| `engine/physics/vehicle.h/.cpp` | `VehicleControls`, `WheelState`, `Vehicle` |
| `engine/game/player_input.h/.cpp` | `GameAction`, `ActionState`, `InputSource`, `KeyboardSource`, `PlayerInput` |
| `engine/scene/chase_camera.h/.cpp` | `ChaseTarget`, `chase_target_of(Vehicle)`, `ChaseCamera` |
| `tests/test_vehicle.cpp` | 11 Testfälle gegen `GLOBALB.BUN`, `FlatGround` und eigene Testböden |

Die wichtigsten Aufrufe:

```cpp
std::vector<CarInfo> load_car_infos(const ChunkFile& globalb);          // wirft bei fehlendem Chunk oder falschem Layout
const CarInfo& find_car_info(const std::vector<CarInfo>&, const std::string& name);

Vehicle(const CarInfo& info, const GroundSource& ground);              // kopiert info, ground muss länger leben
void Vehicle::reset(Vec3 position, float heading);                     // auf den Boden unter position, heading 0 = +x
void Vehicle::step(const VehicleControls& c, float dt);                // teilt intern in Schritte <= 1/240 s
Mat4 Vehicle::world_matrix() const;                                    // Zeilen vorn, links, oben, Position (D3D-Konvention)
// Zustand: position, velocity, heading, yaw_rate, speed, forward_speed, slip_angle, gear, rpm, clutch,
// engine_output, steer_angle, grounded, wheel(i) (Last, Kräfte, Schlupf, blockiert, Drehwinkel)

PlayerInput input; input.add_source(std::make_unique<KeyboardSource>(window));
input.update(); input.controls(); input.pressed(GameAction::Camera);

ChaseCamera cam(info); cam.set_ground(&ground); cam.update(chase_target_of(vehicle), dt);
cam.view(); cam.fov_y(); cam.cycle_pov(); cam.cut();
```

Koordinaten: Welt Z oben (Caliko06 track.md). Fahrzeug x vorn, y links, z oben, Ursprung im Bezugspunkt der Radpositionen. Geprüft am RX7-Modell: die Bremslichter liegen bei x -2.15 (hinten = -x), die Radmitten bei z 0.12 mit Radius 0.316. Damit liegt der Boden bei z -0.196, und das Dach bei 1.01 sitzt 1.21 m über dem Boden (Höhe laut Daten 1.23). `world_matrix()` passt also direkt zu `GEOMETRY.BIN`. Die Richtung von y (links) ist aus symmetrischen Teilen nicht ablesbar und folgt der rechtshändigen Annahme.

Einheiten wie im Spiel: Masse t, Kraft kN, Moment kN·m, damit ergibt kN/t direkt m/s².

## Belegte Formatfakten

CarTypeInfo, Chunk `0x34600` in `Global/GLOBALB.BUN`: Datensätze ab `(chunk + 0x17) & ~0xf`, also 16-Byte-ausgerichtet ab Dateianfang, 35 zu `0xc90` Byte. Der ausgerichtete Bereich ist genau 35 · 0xc90 groß (Lader `0x57c8b0`, tuning.md Abschnitt 1, carinfo.py). Offsets "phys+X" relativ zu Datensatz+0x110.

| Feld | Ort | Wert RX7 | Beleg |
|---|---|---|---|
| Name, Geometrie | Datensatz+0x0, +0x40 | `RX7`, `CARS\RX7\GEOMETRY.BIN` | carinfo.py, Daten |
| Tuner | Datensatz+0xc54 == 0 | 0 | tuning.md Abschnitt 1 |
| Räder (4 × 0x30) | phys+0x10 | (1.24, 0.73, 0.12), r 0.3157 | Reihenfolge (+x+y), (+x−y), (−x−y), (−x+y); Radius als `+0x10` in 0x587330 |
| Reifen vorn/hinten | phys+0xd0 / +0xf0 | 12, 1, 1, 1.85, 1.46 | `[+0]` Spitzenschräglauf in Grad und `[+4]`/`[+8]` in 0x587740 (Bytes), `[+0xc]` Haftgrenze 0x587830, `[+0x10]` Gleitgrenze 0x587330 |
| Masse | phys+0x110 | 1.22 t | tuning.md, accel.md; GOLF 1.33 im Test |
| Abmessungen | phys+0x114 | 4.28 × 1.75 × 1.23 | 0x576250 (Trägheit als Quader) |
| Trägheit Ixx, Iyy, Izz | phys+0x120, +0x134, +0x148 | 0.465, 2.016, 2.174 | entspricht m/12·(b²+c²), im Test nachgerechnet |
| Anfahranteil | phys+0x1b0 | 0.8 | 0x46d1c0 Eintrag 1 = idle + [0]·(redline − idle); Bedeutung vermutet |
| Achsübersetzung vorn/hinten | phys+0x1b8 / +0x1bc | 4.1 / 4.1 | accel.md §1.3 |
| Antriebsaufteilung hinten | phys+0x1c0 | 1.0 | physics.md (0 Front, 0.5 Allrad, 1 Heck) |
| Gangzahl (int) | phys+0x1c8 | 5 | 0x46d1c0 |
| Kupplungsrate | phys+0x1cc | 4.0 | DriveTrain::GetDerivative 0x46dfa0 (info+0x1c) |
| Übersetzungen R, N, 1..6 | phys+0x1d0 | −3.48, 0, 3.48, 2.02, 1.39, 1.1, 0.85 | 0x46d9f0 (info+0x20+gear·4) |
| Leerlauf, Redline, max | phys+0x1f0..0x1f8 | 850, 8000, 9000 | Engine-Konstruktor 0x46c7c0, 0x46d1c0, 0x46ca90 |
| Drehmomentkurve | phys+0x200, 9 Werte idle..max | Spitze 0.191 kN·m | 0x46c7c0, `lea esi,[edi+0x24]` in 0x46cff0 |
| Turbokurve | phys+0x224, 9 Werte | wird addiert | 0x575bc0 addiert sie bei jedem Aufbau, Laufzeitspitze 0.294 |
| Motorbremse | phys+0x248, 3 Werte idle..max | 0.12, 0.23, 0.2 | `lea esi,[edi+0x38]` bei 0x46d139, −(1 − Gas)·Kurve |
| Luftwiderstand k | phys+0x260 | 0.00043 | accel.md §1.4 (siehe vermutet) |
| Bremsmoment, Handbremse, Anteil vorn | phys+0x274, +0x278, +0x27c | 0.485, 0.5, 0.5 | 0x587330 liest `[+4]`, `[+8]` von phys+0x270; 0x4774a0 |
| Hilfe Basis, Verstärkung | phys+0x280, +0x284 | 0, 2.5 | physics.md (a) |
| Gierbegrenzung | phys+0x288 | 17 | physics.md, 0x585410 |
| Kamerazeilen | Datensatz+0xb60, 5 × 16 Byte; Satz 2 +0xbb0 | 0: −5.8/1.7, 4: −5.8/3.45 aux 3040 | camera.md Abschnitt 4; Zähler 5/5 bei +0xb50 |

Konstanten aus dem Abbild (Speicherabbild der eigenen Installation, Datei-Offset = Adresse − 0x400000):

| Wert | Adresse | Verwendung |
|---|---|---|
| g = 9.8 | 0x7000ac | mit Masse +0x110 multipliziert |
| 0.85 Grundgriff, alle vier Räder | 0x6ffdd8 | 0x4774a0 (Rundkurs, Sprint, Drag) |
| Hilfe max 0.35, v/30, ab 1 m/s, aus bei Handbremse > 0.5 und < 20° | 0x6ffdd4, 0x4773f0, 0x6b72dc | Hinterachshilfe |
| Rampe +1/s, −20/s, min 0.5 | 0x6b70fc, 0x6b7100, 0x6b7104 | this+0x7c |
| Handbremse: vorn 0, hinten 1, über 0.2 plus 0.5 | 0x6ffe28.., 0x6cc960 | wheel+0x174 |
| Bremse ·4, Handbremse ·10, Blockieren bei 1.2 | 0x6f0784, 0x6f0788, 0x6f078c | 0x587330, 0x587220 |
| Gleitzweig ab 0.5 m/s Radschlupf | 0x6f0780 | 0x587330 |
| Antrieb im Reibkreis ·1.5 | 0x6f0878 | 0x587830 |
| Seitenkraft: 7 Tabellen × 6 Werte, x = 0.8·Last/[+4] von 0 bis 10, ·[+8]·2.5 | Zeiger 0x6f084c, Daten 0x6f07bc, 0x6f0870, 0x6f086c, Schalter 0x6f0868 = 1 | 0x587740 (Bytes gelesen) |
| Belag Asphalt 1.0 | 0x6ef2f4/0x6ef2f8 Zeilen 0..7 | Reibgrenzen |
| Drehmoment ·1.05 | 0x700024 | 0x46cff0 |
| Begrenzer: ab max − 50, 0.05 s Gas weg | 0x6b7214, 0x700004 | 0x46ca90 |
| Schaltpunkt-Suche: Schritt 50, sonst redline − 100 | 0x6b7244, 0x6cc9f8, Schalter 0x700030 = 1 | 0x46d1c0; SKYLINE 1→2 bei 7900 wie accel.md |
| Kupplung öffnet −3·Rate, schließt 1.5·Rate | 0x700034, 0x70003c | 0x46dfa0 |
| Leerlauftrennung bei Gas < 0.3 | 0x46e540 | DriveTrain::Idling |
| Lenkgrenze 45° … 2.9° über 0..160 m/s | 0x705f48 → 0x700178 | 0x460a80 |
| Tastatur: 40 Zeilen zu 0x28 Byte, DIK = dwSemantic & 0xff | 0x702c98 | Standardbelegung |
| FOV 13020 (71.5°), 16384 (90°) | 0x6fbdf4 | camera.md Abschnitt 5 |
| Blickkurve (8 m/s, 0), (13 m/s, 1), Gewicht f² | 0x705b10 | camera_speed.md §2 |
| Nivellierung über 2 s | 0x6cca38, 0x6b6e2c | camera_speed.md §1 |

Standardtasten (0x702c98): Gas Pfeil hoch/Num 8, Bremse Pfeil runter/Num 5, Lenken Pfeil links/rechts bzw. Num 4/6, Hochschalten Einfg/A, Runterschalten Entf/Z, Handbremse Umschalt, Nitro Leertaste/N, HUD Q/5, Kamera C/Eingabe, Rückblick B/rechte Strg, Pause Esc/P, Zurücksetzen R/Pos1.

## Vermutet (eigenes Modell)

| Thema | Annahme | Grund |
|---|---|---|
| Federung | keine; Lastverlagerung quasistatisch mit Schwerpunkthöhe 0.45 m und 0.05 s Verzögerung | Suspension::Update 0x588580 nicht nachgebaut |
| Radträgheit | 0.0012 t·m² plus gespiegelte Motorträgheit (phys+0x1fc, Bedeutung vermutet) | Radintegration des Originals nicht nachgebaut |
| Radschlupf im Haftzweig | baut sich mit 20/s ab, wächst nur bei gekapptem Moment | ersetzt die Integration der Raddrehung |
| Schräglaufwinkel | `atan2(v_quer, max(|v_längs|, 2 m/s))` | Stabilität im Schritttempo |
| Motordrehzahl | starr an den Rädern; nur im 1. Gang und rückwärts gilt die Anfahrdrehzahl als Untergrenze (schleifende Kupplung), dann überträgt die Kupplung keine Motorbremse | Kupplungsmomente 0x46e020 nicht nachgebaut |
| Automatik | Rückschalten unter 75 % der Drehzahl nach dem Hochschalten; Bremse im Stand legt R ein, im R tauschen Gas und Bremse | Ablauf des Originals nicht gefunden |
| Lenkung | Rate 4/s, Rückstellung 6/s; ohne Gegenlenk-Sonderfälle von 0x460a80 | 0x460de0 nicht ausgewertet |
| Luftwiderstand | k·v² mit phys+0x260 | im Original ist phys+0x290 = 0, 0x585410 rechnet dann keinen Widerstand; ohne Widerstand begrenzt nur der Drehzahlbegrenzer |
| Hinterachshilfe | symmetrisch | im Original wirkt der Faktor auf das zweite Hinterrad der Schleife doppelt (physics.md a, "RR gets it twice"). In den Daten ist das zweite Hinterrad (−x, +y), also nach unserer Achslage hinten links; die Zuordnung ist unsicher, deshalb symmetrisch |
| Rollwiderstand | 0.015 je kN Last | nichts belegt |
| Wände | Position zurück, Geschwindigkeit in die Wand weg | bis das Kollisionsmodul Wände liefert |
| Kameraglättung | Rate 10/s auf die Blickrichtung | 0x48afd0 legt Glätter mit 10.0 an, Bedeutung offen |
| Augenabstand zum Boden | mindestens 0.5 m | MinGapTopology 0x483b90 nicht nachgerechnet |
| POV-Reihenfolge | 0, 1, 4, 2, 3 | Optionen 0x758938 zur Laufzeit belegt |

## Messwerte (nfsu_test, FlatGround, dt 1/60)

| Fall | Ergebnis |
|---|---|
| SKYLINE 0 bis 60 mph | 3.25 s (accel.md: Modell 3.56 s ohne Schaltverlust, Originallauf mit Teilen 3.1 bis 3.3 s) |
| RX7 0 bis 100 km/h | 4.07 s |
| RX7 Drehzahl nach 1→2 | 4560 U/min (Schaltpunkt 7900 · 2.02 / 3.48 = 4586) |
| GOLF 0 bis 100 km/h | 8.18 s |
| RX7 nach 60 s Vollgas | 273 km/h im 5. Gang |
| RX7 Vollbremsung 100 bis 0 | 31.5 m, 2.28 s, Kurs unverändert (Räder blockieren, keine ABS-Logik im Original belegt) |
| Kreisfahrt 60 km/h, Lenkung 0.6 | Gierrate ±0.969 rad/s links und rechts gleich, Schwimmwinkel 0.006 rad, Schwankung 0.009 rad/s |
| Stillstand 10 s mit Volleinschlag | 0 m Weg |
| Schritttempo mit Volleinschlag | bis 1.6 m/s, Gierrate springt höchstens 0.013 rad/s je Frame |
| Handbremse bei 72 km/h | nur Hinterräder blockiert, Heck bricht aus |
| Hang 15 % | rollt bergab, Nase zeigt nach oben |
| Wand bei x = 30 | Vorderachse bleibt bei 30.0 |

## Auffällig

- **Teilgas zieht kaum.** Nach 0x46cff0 ist das Motormoment Kurve·1.05·Gas − (1 − Gas)·Motorbremskurve. Beim RX7 ist die Motorbremskurve (0.12 bis 0.23 kN·m) fast so groß wie die Antriebskurve. Unter etwa 50 % Gas ist das Moment über den ganzen Drehzahlbereich negativ. Mit der Tastatur (0 oder 1) fällt das nicht auf; bei analogen Pedalen braucht es vermutlich eine Kennlinie. Ob `Engine+0x80` (vom Konstruktor 1.0) eine solche liefert, ist offen.
- **Motorbremse im ersten Gang** ist stark, etwa 8 m/s² bei 5000 U/min, gekappt durch den Reibkreis. Im Original begrenzt vermutlich die Kupplung (0x46e020).

## Offene Punkte

- Federung 0x588580 und Radlast 0x586f10 echt nachbauen (statt quasistatisch), dann auch Nicken und Wanken sichtbar.
- Raddrehung wie im Original integrieren (DriveTrain::GetDifferentialAngularAcceleration 0x46d9f0, Kupplungsmoment 0x46e020).
- Nitro: Tank aus phys+0x2a0..0x2ac, Zusatzmoment Kurve·Stärke über die Tabelle `[edi+0x60]` (Daten 0x6fff34, 0x46cff0). Die Taste ist belegt, die Physik fehlt.
- Lenkbegrenzer 0x460a80 vollständig (Gegenlenken im Drift, zweite Tabelle 0x705f5c, Faktortabellen 0x705f70/0x705f84, Rate 0x460de0).
- Upgrades (RebuildPhysicsInfo 0x57f2b0, Tabellen ab phys+0x2b0): `CarInfo` hält nur den Serienstand plus Turbokurve.
- Driftmodus (Gierdämpfung 0x479350) und Dragmodus.
- Wände wirken nur, solange das Auto aufliegt; in der Luft fliegt es durch (follow_ground prüft Wände nur mit grounded).
- Belag je Fläche: die Reibfaktoren 0x6ef2f4/0x6ef2f8 hängen am Flächentyp. `GroundHit` liefert noch keinen.
- Kamera: Mathematik von 0x48ec00 (gleitender Mittelwert), Augenfaktor 1.3 bei Bodenkontakt (0x6b6eb0), Kollision 0x483430/0x483b90, Kamerawackeln 0x575040.
- DirectInput 8 als zweite `InputSource` (Aktionstabellen, EZ-Wheel-Achsen, hud_input.md).

## Integrationsnotiz für app/main.cpp

Benötigt im Modus `track`: GLOBALB.BUN laden, Auto erzeugen, Eingabe und Kamera anlegen, Physik mit festem Schritt laufen lassen. Den Boden liefert das Kollisionsmodul als `GroundSource`. Bis dahin reicht `FlatGround` auf der Starthöhe.

```cpp
#include "game/player_input.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/vehicle.h"
#include "scene/chase_camera.h"

// Start (nach dem Laden der Route): start und dir wie bisher aus route[0], route[1].
const std::vector<CarInfo> car_infos =
    load_car_infos(ChunkFile::load(path_join(path_join(opt.data_dir, "Global"), "GLOBALB.BUN")));
const CarInfo& car_info = find_car_info(car_infos, opt.car);
FlatGround flat(start.z);                       // später: GroundSource aus TRACKB 0x34130..0x34134
const GroundSource& ground = flat;
const float start_heading = std::atan2(dir.y, dir.x);
Vehicle vehicle(car_info, ground);
vehicle.reset(start, start_heading);
ChaseCamera chase(car_info);
chase.set_ground(&ground);
PlayerInput input;
input.add_source(std::make_unique<KeyboardSource>(window));  // window muss input überleben

// Hauptschleife: fester Physikschritt, Kamera je Frame.
constexpr float kPhysicsStep = 1.0f / 60.0f;
static float accumulator = 0;
input.update();
if (input.pressed(GameAction::Camera)) chase.cycle_pov();
if (input.pressed(GameAction::Respot)) {
    vehicle.reset(start, start_heading);
    chase.cut();
}
VehicleControls controls = input.controls();
accumulator = (std::min)(accumulator + dt, 0.25f);
while (accumulator >= kPhysicsStep) {
    vehicle.step(controls, kPhysicsStep);
    controls.shift = 0;                            // Schaltwunsch nur im ersten Schritt
    accumulator -= kPhysicsStep;
}
chase.update(chase_target_of(vehicle), dt);
const Mat4 view = chase.view();
const Mat4 proj = Mat4::perspective(chase.fov_y(), float(device.width()) / float(device.height()), 0.5f, 1500.0f);
d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&proj));
city->draw(d3d, textures, chase.eye(), 600.0f);
car_world = vehicle.world_matrix();              // Modellursprung = Bezugspunkt der Physik (geprüft am RX7)
for (const auto& m : car) m->draw(d3d, textures, car_world);
```

Hinweise für die Integration:

- `set_camera` in `main.cpp` hat das FOV fest auf 0.9 rad; für die Verfolgerkamera `chase.fov_y()` durchreichen.
- `Window` schließt bei Esc das Fenster. Esc ist im Original auch Pause (0x702c98); wer Pause will, muss das in `Window::handle_message` ändern.
- `Window` meldet nur `VK_SHIFT`, nicht links und rechts getrennt. Beide Umschalttasten sind Handbremse, wie im Original.
- Die freie Kamera (`FreeCamera`) benutzt W/A/S/D, Q/E und die Pfeiltasten. Die Pfeiltasten kollidieren mit Gas und Lenkung, deshalb im Fahrmodus nicht beide gleichzeitig aktualisieren.
- Räder: `vehicle.wheel(i).contact`, `.steer` und `.spin_angle` reichen, um die Radmodelle (`<CAR>_KIT00_WHEEL_A`, Mitte im Ursprung) zu setzen. Radpositionen relativ zum Auto stehen in `car_info.wheels[i].position`.
