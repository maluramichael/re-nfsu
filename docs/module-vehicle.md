# Modul vehicle: Fahrphysik, Steuerung, Verfolgerkamera

> Das Fahrmodell (Federung, Radlast, Raddrehung, Motor, Kupplung, Automatik, Lenkung) steht in `module-dynamics.md`, dort auch die Messwerte und offenen Punkte. Hier: Datenformat, Tastatur und Kamera.

Meilenstein 3/4. Das Paket liefert das fahrbare Spielerauto: Fahrzeugdaten aus `GLOBALB.BUN`, Fahrphysik nach dem PhysicsMover von `Speed.exe`, Tastatureingabe mit der Originalbelegung und die Verfolgerkamera.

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
