# Frontend: 3D-Hintergrundszene

## Hintergrundszene (05.12.2026)

Im Hauptmenü und in der Autowahl fährt das Auto durch einen Tunnel (`engine/scene/fe_scene.*`, eingebunden in `app/menu_mode.cpp`). Gelesen am Dekompilat des Caliko06-Klons (Commit `78f6fc3`) und an den Daten; drei Namen des Klons passen nicht zur Aufgabe der Funktion: `DrawEmitters` zeichnet die Straßensegmente, `Emitters_DrawFlares` deren Flares, `CarOverlays_QueueByView` den Himmel.

- **Daten:** Solids `TRFE_ROAD02_A` und `TRFE_ROAD02_02_A` bis `_09_A` (ein Segment, 100 m lang, gemessen), `SKYDOME` aus `FrontEnd/FrontB.lzc`; Texturen und Texturrecords (Alphatest, Mischen) aus `FrontEnd/Road_Segment.bin`. Die Suffixe sind eigene Modelle je Durchgang: `_A` Hauptansicht, `_Z` nasse Straße (gespiegelt), `_Y` Umgebungskarte des Autos (Init 0x4ada60, belegt).
- **Texturen außerhalb von Road_Segment.bin (06.12.2026):** Das Spiel sucht in allen geladenen Paketen (Solid_ResolveTextures 0x53f9b0, Texture_FindByHash 0x5461c0). `HEADLIGHTGLOW`, der Lichtschein an den Pfeilern in `TRFE_ROAD02_03_A`, liegt in `Global/GLOBALB.BUN` (Mischart 2, additiv). Ein Hash (0xc2456b43, sechs Dreiecke) steht in keinem Paket: dafür nimmt das Spiel `DEFAULTALPHA` (0x735514), eine vollständig durchsichtige Textur. Vorher zeichnete die Engine beide mit ihrer weißen Ersatztextur deckend, das waren die beigen Vierecke an der Decke.
- **Straße:** fünf Segmente bei x = 200 - (Weg mod 100) - k * 100, z = 0,291, Schleife 200 m; das Auto steht bei x = 0 mit der Front nach +x (0x4ae530, 0x4ae650, belegt).
- **Tempo:** Ziel 50 km/h im Hauptmenü, 20 in Garage und Autowahl, 1 in der Felgenwahl (siehe unten); Annäherung 10 km/h je Sekunde; Pendeln ±(2 sin(0,125 t + 51) + 3 sin(0,2 t + 117)) km/h, ab 20 km/h voll, unter 5 km/h aus (0x4ae222..0x4ae381, belegt).
- **Kamera** (`SelectCarCameraMover` 0x486c80, Update 0x4870c0, Matrixkette 0x487680): Parametersatz Elevation, Gier, Abstand, Roll, Sichtwinkel (horizontal), Versatz, Ziel. Hauptmenü fest auf Preset 0 (87,239°, 223,068°, 3,19, Roll 6,626°, 68,466°), Autowahl auf dem Standard-Orbit (93°, 115°, 6, 45°, Ziel (0, 0, 0,75)). Übergang kosinusförmig, Dauer (|dElevation| + |dGier| + 2 |dSichtwinkel|) * 0,0055 s, mindestens 0,3 s (belegt). Augenposition eye = Rz(-Gier) * Rx(-Elevation) * (-Versatz - (0, 0, Abstand)): Deutung vermutet; die Blickrichtung der Autowahl (schräg von hinten links) passt zum Vergleichsbild `docs/media/garage.png` im Klon. In der Garage dreht Ziehen mit der linken Maustaste Gier und Elevation, das Mausrad startet die freie Sicht und zoomt nicht (beide Abstandsgrenzen sind 6; `MenuMode::look_around`, 0x4b0c00).
- **Car** (`engine/frontend/scene_car.h`, NFS-7671): the ride at `0x748850` stands behind all menus and lives as long as the program, also over a race.
  - The profile page (0x417700) puts the preset `FE_SKYLINE` (`PresetRide`, FrontB 0x30220) on it on every visit. The main menu (0x4b2c30) does so only once per program: it sets the flag `0x78eb10`, and nothing clears it. Car selection, garage, career and covers put their car on it, every other page leaves it. Here the app keeps it in `Context::menu_car`.
  - Performance levels are stock: 0x417600 clears them, the preset has parts only.
  - `DUMMY_SKIN1` and `DUMMY_WHEEL1` are no parts. Both constructors write the two hashes to +0x444 and +0x448 of the ride: the names of the textures into which the game mixes the paint skin and the rim. `assemble_car` makes textures of its own for that, so nothing of them is missing in the picture.
  - Rims: 0x5aa800 mixes the texture of the rim with the colour in slot 41, with white if the slot is empty (0x5aa880). `FE_SKYLINE` names colours in slots 39 and 41 that no part has, so its rims and brakes keep the look of the file.
  - Ground: z = ground clearance + 0.02, the wheels turn with the road (radius fixed at 0.32 m here).
  - Tests: `scene_car_first_and_later_main_menu`, `scene_car_profile_page`, `scene_car_fe_skyline_paint`, `frontend_profile_showroom_fe_skyline`.
- **Kein Nebel** im Frontend (die Werte werden berechnet, aber nie gelesen).
- **Schmuck neben dem Logo:** die Ringe (`circle.tga`), die blinkenden Balken und die Pfeile (`arrow3.tga`) im Hauptmenü gehören zum Paket und laufen dort als Schleifenskripte. Im Abbild verweist kein Code auf ihre Objekthashes, sie bleiben also sichtbar.
- **Tests:** `fe_scene_camera_and_motion` (Augenpositionen, Übergangsdauer, Annäherung, Pendeln), `fe_scene_render` (offscreen: Tunnel und Straße im Bild, Straße bewegt sich).
- **Leerlauf-Orbit (Karte 3368, `FeIdleOrbit` in `scene/fe_scene.h`, eingehängt in `MenuMode::update_idle_orbit`):** In Autowahl und Garage dreht die Kamera in der Standardansicht (nicht in der Ansicht eines Teils, NFS-6487) nach 30 s ohne Taste mit 9°/s um das Auto, die Elevation pendelt mit 29 s Periode um höchstens 1,5°/s (Grenzen 85 bis 140°). Die erste Taste danach übernimmt die Drehung und fährt mit dem gewohnten weichen Übergang zurück zum Standard. Die Schwelle von 120 s bei gesetztem Merker (`[S14 0x735e7c]`) ist nicht umgesetzt; die Sinuskurve beginnt bei Leerlaufbeginn (vermutet, das Original rechnet mit der Gesamtzeit). Belegt mit `-mode menu -keys accept,accept,accept -shot-at 40`: Rückansicht nach 8 s, Seitenansicht nach 40 s; Test `fe_scene_idle_orbit`.

## Stage 2 (card 3368)

- **Wet road** (view 4 of `RenderFrameMain` 0x409580): a 320 x 240 target gets `TRFE_ROAD02_Z` (three segments, modelled below z = 0), the car mirrored at z = 0 without shadow and the lamp flares in mode 2. The road mesh of `_A` carries mesh flag 0x40 and is drawn with `worldreflect`, the same shader as in races (`FrontEndScene::draw_reflection`).
- **Environment map:** six faces per frame with `TRFE_ROAD02_Y` and the lamp flares in mode 1, bound to the car through `CarEnvironment`. The sky stays empty, `FrontB.lzc` has no `SKYDOME_ENVMAP`. `TRFE_ROAD02_Y` contains the tunnel ceiling (z = 4.9 to 11.8 m, measured). The lower cube face is black in the default orbit view.
- **Flares:** flare type 9 at the four `TRFE_ROAD02_FLARE` markers of every segment, and the head and tail lights of the car (1.0 and 0.7). They test depth, so from the standard camera the ceiling structure hides most lamps.
- **Car change** (`FeCarSwap`, state machine of 0x4b0340): the camera turns (yaw 55, twice the usual time), the old car leaves with 25 m in 1.5 s while the camera follows (elevation 115, yaw 0, 3.2 times), the new one comes in from -15 m in 1.5 s. New parts of the same car and magazine covers appear at once. The first car of the menu drives in.
- **Cameras per category:** front, rear, side, hood, roof, spoiler, wheel, exhaust and headlight views in `MenuMode::camera_goal`, already on the highlighted category. The angles are our own; the original takes them from a table by part type (0x6fb0b0) that is not copied into this repository.
- **Tests:** `fe_scene_car_swap`, `fe_scene_wet_road` (mirror image on the road only), `fe_scene_flares` (tail light, ceiling lamp seen from below), `fe_scene_environment` (reads the six cube faces on both renderers: ceiling above, black below).
- **Underground magazines (Speed.exe 1.4):** The MAGAZINES list draws only its 2D screen and disables the tunnel at 0x4e9662. The cover draws the car between two 2D layers. Its constructor at 0x513780 sets the flag at 0x735768, which skips the `PLATFORM` draw at 0x4b1b70. See [Magazine screens](karriere-bildschirme.md#magazine).
- **Not implemented:** the 120 s idle threshold.

## Light trails

Speed.exe 1.4 checks Light Glow and Light Trails in the main view at 0x409580. The highest graphics preset enables both. The pass at 0x409b70 fades the previous trail, draws the view's flares with scene depth, then adds the trail to the scene. The sources include tunnel lamps (0x4ae7d0) and car lights (0x570c70 and 0x570d00). The wet road and environment faces have their own flare draws earlier in the frame.

`FrontEndScene` uses the race's `PostProcess` before the menu overlay. `fe_scene_light_streaks` checks that the trail builds up, fades after the light leaves, and clears when the effect resumes.

## Target speed of the road

Card NFS-7648, read in the disassembly of an own copy of Speed.exe 1.4, not watched in the running original. The road keeps its target speed until a screen sets another one. Only five places do:

| Place | Target |
|---|---|
| Change between main menu and car view (0x4b14e0) | 50 or 20 km/h |
| The visual page of the garage opens (0x505c29) | 20 km/h |
| The page of the rim brands opens (0x50cd34) | 1 km/h |
| The colour table opens (0x4dabc3), only for the paint of the rims (entry 3 of the visual page, area 4 of the paint menu) | 1 km/h |
| The colour table closes (0x4dae41) | 20 km/h |

The list of rims of a brand sets nothing, so it keeps the 1 km/h of the brands. The paint of the body, the spoiler and the other areas and the colours of vinyls stay at 20 km/h. Here `GarageScreens::choosing_rims` answers it from the open page, and `MenuMode::update_car` sets the target. Test: `garage_choosing_rims`.
