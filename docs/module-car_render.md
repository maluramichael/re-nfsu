# Modul car_render: Auto-Darstellung nach car.efx

zweite Runde. Ersetzt die Näherung in der festen Pipeline aus car_visual (Glanz und Spiegelung mit Sichtfaktoren 0.25 und 0.35, konstante Spiegelfarbe) durch die Rechnung des Spiels: Vertex- und Pixelshader nach `fx/car.efx`, Licht aus Kugelflächenfunktionen wie Speed.exe sie auf der CPU baut, Materialkonstanten wie 0x40fae0, Umgebungs-Cubemap, Lackhaut mit GLOSS als Spiegelmaske, Schatten unter dem Auto und Räder mit Lenkung, Drehung und Einfederung. Zusammenbau der Teile (Teile-DB, Marker, Texturumleitung) steht weiter in `module-car_visual.md`.

Quellen: `fx/car.efx` und `fx/world.efx` aus dem Spielverzeichnis (XOR 0xAA, nur gelesen, entschlüsselt nach `.local/fx/`), Dekompilat Caliko06 `census/ghidra/decomp_0x401000_0x4a6800.c`, `decomp_0x4a6800_0x54c000.c`, `decomp_0x54c000_0x5f1800.c`, dazu eigenes Disassembly des Speicherabbilds der eigenen Installation (capstone).

**Adressen der Laufzeitvariablen nur aus dem Disassembly.** Ghidra nennt für .bss-Variablen teils um 0x10 verschobene Adressen: der Vergleich bei 0x542eaa liest `[0x77a910]` (Ghidra: 0x77a920), der Lichtrahmen liegt bei 0x78ea30 (Ghidra: 0x78ea40, die Bytes `40 ea 78` kommen im Code nicht vor, `30 ea 78` sechzehnmal). Konstanten in .rdata (0x6b..., 0x6c...) stimmen überein.

## Dateien

| Datei | Inhalt |
|---|---|
| `shaders/car.vs.hlsl`, `shaders/car.ps.hlsl` | Technik `car` aus car.efx, vs_2_0/ps_2_0 |
| `engine/gfx/car_lighting.h/.cpp` | Kugelflächenfunktionen, Studiolichter, Lichtrahmen, LocalEyePos (ohne D3D) |
| `engine/gfx/surface_look.h` | `CarMaterialConstants`, Flag-Regel `gate_car_material`, `SurfaceLook` |
| `engine/gfx/car_mesh.h/.cpp` | `CarMesh` zeichnet mit car.efx, `begin_car_pass`/`end_car_pass`, `make_car_program` |
| `engine/gfx/car_environment.h/.cpp` | `CarEnvironment`: Cubemap 128 A8R8G8B8, Seiten im Ansichtsraum der Kamera |
| `engine/gfx/car_skin.h/.cpp` | `composite_car_skin`: Lackhaut aus Grundfarbe und Ebenen mit Maske |
| `engine/scene/car_model.h/.cpp` | `CarScene`, `CarPose`, `CarWheelPose`, `car_wheel_matrix`, Schatten, `car_material_constants` |
| `engine/assets/car_parts.h/.cpp` | Material: neu `alpha_range` (+0x54 - +0x50) |
| `tests/test_car_render.cpp` | Formeln gegen Dekompilat und Abbild, Bestand der Netzflags (`NFSU_CAR_CENSUS=1`) |
| `tests/test_car_render_shots.cpp` | Bilder mit `NFSU_CAR_RENDER_SHOTS=<ordner>` |

## Exakt wie im Original

| Was | Wie | Beleg |
|---|---|---|
| Shaderrechnung | Zeile für Zeile car.efx Technik `car`: Diffus aus HarmonicCoeff[10] an der Normale mal (DiffuseMin + N.V * DiffuseRange), Glanz aus denselben Koeffizienten am Spiegelvektor mit pow(w, SpecularPower), Env-Gewicht pow(N.V, EnvmapPower) in COLOR1.w, Spiegelvektor mal WorldView für die Cubemap; PS `2 * tex * diffuse + 2 * tex.a * (spec + 2 * env)`. COLOR0/COLOR1 auf [0, 1] geklemmt wie vs_1_1 | fx/car.efx |
| Registerinhalte | WorldViewProj = Welt * ViewProj, WorldView = Welt * View | 0x410400 |
| Materialkonstanten | DiffuseMin = rgb(+0x34) * (+0x30), w = +0x50; DiffuseRange = rgb(+0x44) * (+0x40) - Min, w = +0x54 - +0x50; Specular wie dort mit w = 0; Envmap mal [0x6cc7dc] = 0.5; SpecularPower = [0x7070d4] = 1.1 * (+0x58) ohne Untergrenze; EnvmapPower = +0x7c | 0x40fae0, Test `car_render_material_constants` aus den Rohbytes von CHROME |
| Flag-Regel | Envmap 0, wenn Netzflag 0x100 fehlt oder keine Cubemap da ist ([0x700e74] = 0); sonst Diffus und Glanz 0, wenn 0x80 fehlt | 0x40fae0. Bestand: alle Auto-Solids tragen 0x80 (car.efx über Mesh_FixupGroups 0x40c890), fünf ohne 0x100 (z. B. RX7_KIT00_ENGINE_B) |
| Zustände je Material | durchsichtig (TPK +0x56): Alphablending, CULL 2 (CW), Tiefe schreiben; sonst CULL 1 (NONE) | RenderQueue_BindMaterial 0x40f3d0, Zweig Effekt 5 |
| Sampler | diffusemap WRAP, LINEAR; Cubemap CLAMP, LINEAR | car.efx |
| Studiolichter | sieben Einträge (Azimut, Höhe, Stärke) aus 0x6f3e18 (Spielzustand [0x77a910] == 3, Frontend) bzw. 0x6f3e78 (sonst), Richtung über 0x542360 mit (Azimut + 180, 90 - Höhe), Winkel auf 16 Bit wie Angle16SinCos 0x564bd0 | PathB 0x542e40 ab 0x542efe; Werte aus dem Abbild: Frontend (40, 30, 221.82), (295, 15, 144.59), (180, 50, 67.66); Rennen (40, 30, 172), (295, 15, 123), (180, 50, 141); Einträge 3..6 Stärke 0 |
| Lichtrahmen | Lichtrichtung (x, y, z) als (-y, -z, x) mal Transponierte von [0x78ea30]; [0x78ea30] ist die LookAt-Drehung der Kamera aus View_BuildMatrices 0x40ad60 (Baustein 0x40b780, Oben [0x7064d0] = (0, 0, 1)): s = f x oben, r = f x s. Die Lichter hängen also an der Kamera | Disassembly 0x542f3d..0x542fb2, 0x40ae40, 0x40b780 |
| Farbe und Abfall | Stärke / 255 auf r, g, b; Helligkeit 0.29 r + 0.54 g + 0.17 b; Summe S; alle Farben mal 1 - f(S) mit f = 0x542dc0 (1 / p(x)^4, Näherung e^-x), über [0x6f3ee4] = 2 mal 2 / S | 0x543310..0x5433ef |
| Kugelflächenfunktionen | SH_AddDirectionalLight mit den Konstanten 0x6cc87c..0x6cc8a4, auch die Eigenheit: yz-Term mal 0.429043, xy und zx mal 0.858086 | Disassembly 0x5416e0..0x541836, Test `car_render_sh_single_light` |
| Lichtpaar | Licht aus dir mit Gewicht [0x6b6344] = 1, dazu Farbe mal [0x6cca98] = -0.05 aus -dir | 0x541bf0 |
| Normierung | Helligkeitskanal auf L2-Norm [0x6f3e0c] = 0.8 | 0x541fc0 mit (1.0, 1, 0.8) aus 0x6f3e04 |
| LocalEyePos | Auge minus Autoposition in Autokoordinaten, Länge auf [2.78, 2.78] begrenzt ([0x6b6348], [0x6b634c]), w = 1 | 0x542c20, Test `car_render_light_rig_constants` |
| Cubemap-Format | 128 x 128 ([0x702a84]), eine Stufe, RENDERTARGET, A8R8G8B8, Tiefe D24S8; Seiten an der Kamera, keine Autos darin | ReflectionCube_Create 0x40b340, RenderFrameMain 0x409580 |
| Lackhaut-Grundfarbe | (GLOSS << 24) / BLUE / GREEN / RED aus den Attributen des Lackteils, als ARGB: Alpha = GLOSS (alle Serienlacke 128) | CompositeSkin 0x5a9d46..0x5a9da9, Namen an 0x6c3ce0, 0x6c7a28, 0x6c7a30, 0x6c7a38 |
| Türlinie | Ebene `<AUTO>_DOORLINE` (Bodykit `_DOORLINE_KIT`, Breitbau `_DOORLINE_WIDEBODY`) mit Maske `<Name>_MASK` (String 0x6b7e14); Maske >= 0x80 ersetzt, 0 lässt stehen | GetDoorLineHash 0x5a96b0, CompositeSkin, 0x5a8a50 |
| Schatten | Stufe 0 aus, Stufe 1: 4x4-Gitter über den Hüllquader (Kanten + 0.1), Frontend x 1.115 / y 1.0, Rennen 1.05 / 1.05, UV in Dritteln, Farbe 0x808080, Alpha klemm(oben.z) * (1 - h) * (Frontend 0x5c, Rennen 0x72), size * (0.75 h + 1), the neon fades with (1 - h) too; h = height of the car above the ground / 3 m, clamped to 0..1, 0 in the front end, Höhe Frontend 0.02, Rennen Boden + 0.04, innere vier Punkte + 0.08; Textur `<AUTO>_SHADOWFE` bzw. `_SHADOWIG`; Darstellung wie world.efx (Textur * Farbe * 2). Stufe 2: zusätzlich der hochwertige Umriss mit `SHADOWRAMP` (GLOBALB, 128x8, Alpha-Verlauf) um die Fußhülle des Autos (Original: projizierter Umriss, 0x56dc30 ab Bedingung `1 < [0x700e7c]`). Frontend heißt: lokaler Merker `([0x77a910] == 3)`, gesetzt bei 0x56dcc5, gelesen bei 0x56eb33 | Render 0x56eb0f..0x56efc6, h 0x56e35e..0x56e431 with 0x6b5d80 and 0x6b5d84, 0x56a130 (Textur), Konstanten 0x6b5d88..0x6b5dcc, 0x6f1ad4, 0x6cca58; 0x56cf10 (Outline), 0x56d0c0 (Rampensäume) |
| Radmatrix | Skalierung y Breite / 0.184, Verschiebung -Breite * 0.5, Radmatrix mit y = 0, danach Querversatz | Render 0x56f945 ff., FUN_0042a120 |

## Street lamps on the cars

The lamps of a track light the cars. Read in Speed.exe 1.4 through Caliko06's decompilation (`census/ghidra/decomp_0x4a6800_0x54c000.c`, `decomp_0x54c000_0x5f1800.c`); `engine/assets/light_tree.h`, `engine/gfx/car_lighting.cpp`, tests `light_tree_query` and `light_tree_cars_1001`.

- **Data** (chunk 0x80135000 in `TRACKB<id>.lzc`, loaded by 0x540f10): 0x135001 header (version 3 at +8, number of lights at +0x18), 0x135002 boxes (0x10 byte header with the number of boxes at +8, then 0x30 byte per box: centre +0, s16 count +0xe, half size +0x10, ten u16 entries +0x1c), 0x135003 lights of 0x60 byte (type +4, switched on +7, r g b +0xc, position +0x10, radius +0x1c, direction +0x20, inner radius +0x30, name +0x40). All parts start at a multiple of 16.
- **Tree** (0x5413e0, walk 0x58dc50 and 0x58dca0): box 0 is the root. A box with a positive count holds boxes, else it is a leaf with up to ten lights. The first leaf that holds the car position wins.
- **One light** (0x5411b0): nothing from the radius on, full up to the inner radius, between them linear in the squared distance.
- **On the car** (0x542e40): after the seven studio lights, colour * 1.5 ([0x6b6340]) * weight / 255, direction from the car to the lamp in the world (not turned with the camera). The lamps count in the sum that dims all lights.
- **Game data**: 30 tracks with 74 to 896 lamps (`_StreetlightAtoE_` grey 150, two warmer alley and wood lamps), radius 20 or 30 m, 1099 has none. All lamps are type 2. The four "AmbientSun" lights of type 0 go to a colour the car lighting does not read and are skipped. The spot lights of the code (type 3, a cone) are in no track and are not built.

## Bewusst anders oder vermutet

- **Drehung der Koeffizienten**: Render baut die Koeffizienten in Weltkoordinaten (PathB ohne Automatrix) und dreht sie mit 0x542400/0x541c90 in den Autoraum. Hier als exakte Drehung des quadratischen Polynoms (Test `car_render_sh_rotation`), nicht als Nachbau von 0x541c90. Für Räder, Auspuff und Kennzeichen je Teil mit dessen Matrix (Zeilen normiert); im Spiel bekommen die Räder je einen eigenen Lichtaufbau (Aufrufe von 0x5437f0 je Rad, Render 0x56f9xx), für die Markerteile ist es nicht gelesen.
- **RGB-Normierung aus**: 0x541fc0 normiert die Farbkanäle nur bei `[0x735540] != 0`. Im ganzen Code stehen nur Leser (0x54344f, 0x543f97), kein Schreiber mit fester Adresse: als 0 angenommen.
- **Mischen der Haut**: Masken 1..0x7f mischen mit m / 128 (belegt, 0x5a8d71..0x5a8de2, Faktor [0x6cc7cc]). Mip-Stufen per 2x2-Mittel (das Spiel sperrt nur Stufe 0). Größe der Haut wie die Türlinie (GetTempCarSkinTextures 0x5aa2d0 nicht gelesen). Die vier Zauberfarben (0xbfff00ff, 0xbf0000ff, ...) bekommen danach die Farben der Slots 37..40 (PAINT_ENGINE/SPOILER/BRAKE/EXHAUST), siehe `module-garage.md`.
- **Blendfaktoren**: BaseSrcBlend/BaseDestBlend setzt 0x410550 aus Registern, deren Werte nicht gelesen sind; hier SRCALPHA / INVSRCALPHA.
- **Reihenfolge**: erst alle undurchsichtigen, dann alle durchsichtigen Gruppen. Die Warteschlange des Spiels sortiert nach Effekt und Textur.
- **Cubemap-Seiten**: Orientierung nach den D3D-Cubemap-Regeln im Ansichtsraum der Kamera, geprüft gegen texCUBE (Test `car_render_cube_faces`). Die Seitenkameras des Spiels (0x40ad60 mit 0x40ba40, 0x40b990 und y-Spiegel) sind nicht Zeile für Zeile gelesen; Auge an der Kamera, Nah/Fern 0.5/3000 vermutet. Eine geteilte Tiefenfläche statt sechs. Der Takt folgt der Originaltabelle 0x702ac0 (`Car Environment::face_mask`, Test `car_render_reflection_face_cycle`): Stufe 0 aus, Stufe 1 eine Seite je Bild, Stufe 2 drei Seiten im 4er-Zyklus, Stufe 3 alle sechs Seiten je Bild. Der Inhalt (Welt) kommt vom Aufrufer.
- **Schatten**: The original measures h from the origin of the car, which is a few decimetres above the road when the car stands, so there even a parked car has a slightly larger and paler shadow. Here a car on its wheels counts as 0 (with 2 cm of slack for the springs), so h is lower by a fixed amount in a jump. The ground under the 16 grid points comes from `CarScene::ground->query` (`GroundQuery__FindSurfaceBelow 0x440a40`), so the shadow follows slopes and does not sink under the road when the body rolls or bounces. Without a ground (`CarScene::ground` is null) the shadow lies on the plane of the wheels. Im Frontend steht die Höhe 0.02 relativ zur Radaufstandsfläche statt absolut. Adressmodus CLAMP für das Texturflag +0x51 = 2 vermutet. Stufe 2 zeichnet den hochwertigen Umriss als angenäherte konvexe Fußhülle mit `SHADOWRAMP`-Rand (0.333 m) statt der projizierten Silhouette aus 0x56cf10/0x56d0c0; die Fußhülle stammt aus den Fahrzeug-Vertices.
- **Car Geometry Detail**: off starts at LOD B, on at LOD A. RenderFrame 0x40a580 sets `[0x734608]` and `[0x73460c]` to 1, from where CarRenderInfo::Render 0x56dc30 starts its LOD choice; the original still steps down with distance, while this engine keeps the chosen start LOD. Changing the option reloads the menu car and rebuilds race cars and traffic in the pause screen.
- **Radachsen**: Lenkung um z (positiv links), Drehung um y (positiv vorwärts), Einfederung nach oben; die Radmatrizen des Spiels kommen fertig aus dem Fahrzeug (FUN_0042a120 kopiert sie), deren Aufbau ist nicht gelesen. Die Seitendrehung der linken Räder (turn_around_z) steckt im Spiel vermutlich in der Matrix, die Render vor die Radmatrix setzt (nicht gelesen); Render schreibt den Querversatz mit umgekehrtem Vorzeichen in seine Matrix, das gleicht vermutlich der Aufrufer aus (im Bild geprüft: Felgen außen).
- **Vorgabematerial** für Gruppen ohne Material (0xff): DiffuseMin 1, sonst 0 (Zeiger 0x6f3df0, nicht gelesen).
- **CarModel::draw(device, textures, world)** (alte Schnittstelle) nimmt Rennlicht, keine Cubemap (= Grafikstufe 0, exakt die Regel von 0x40fae0) und Räder in Ruhe.

## Offen

- Lichtschein der Scheinwerfer und Bremslichter (CarRenderInfo::DrawLampFlares 0x56d8d0 -> 0x5447c0 -> 0x5443f0, Beschreiber 0x6f3ef8/0x6f3f34/0x6f3f70, Tabelle 0x6f4150, Texturen 0x72fa14 nur Leser 0x544407/0x5447a5, Typ je Marker +0xd ungeklärt; Caliko06 docs/flare_re.md).
- Neon (zweiter Schattendurchgang mit animierter Farbe) steht in `module-garage.md`. Brake discs, door lines and the hood and spoiler layer of the paint: `module-car_visual.md`.
- Shadow of a car on its roof: the original takes |up.z| for the alpha in the race (0x56f020), here it is 0.
- Brems- und Felgenkonstanten des Lichtaufbaus je Rad (0x5437f0 mit Radmatrix) Zeile für Zeile.
- Gerät-Reset: `CarEnvironment` liegt in D3DPOOL_DEFAULT und muss vor `IDirect3DDevice9::Reset` freigegeben und danach neu angelegt werden.

## Bilder

`runde2-car_render-*.png` (Entwicklungsrechner, 1024x768):
- `garage_RX7/SKYLINE/GOLF.png`: Frontend-Licht ohne Cubemap (Grafikstufe 0).
- `garage_*_env.png`: dieselben mit Cubemap aus der Stadt (Start Strecke 1001) als Umgebung; die Garage des Spiels ist nicht nachgebaut.
- `track_*.png`: Strecke 1001 am Start, Rennlicht, Cubemap aus der Stadt, Schatten.
- `wheels_0..2.png`: RX7, Lenkung -0.4 / 0 / 0.4 rad, Drehung 0 / 0.6 / 1.2 rad, Einfederung 0 / 3 / 6 cm.
- `mode_car_*.png`, `mode_race_RX7.png`: `nfsu.exe -mode car` und `-mode race` über die alte Schnittstelle (Rennlicht, ohne Cubemap).

## Prüfen

```
uv run --no-project python -I tools/build.py                                   # nfsu_test mit car_render_*-Fällen
$env:NFSU_CAR_RENDER_SHOTS = "<ordner>"; .local/bin/nfsu_test.exe <spielverzeichnis> car_render_screenshots
$env:NFSU_CAR_CENSUS = "1"; .local/bin/nfsu_test.exe <spielverzeichnis> car_render_mesh_flag_census
```
