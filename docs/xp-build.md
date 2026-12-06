# XP-Build: eigene Engine für NFSU

Auftrag (30.11.2026): eine eigene Engine in C++ nur für Windows XP, aufgebaut auf dem Wissen aus dem Browser-Port von Caliko06. Ein früherer Ansatz, der direkt an der Original-Exe ansetzte, ist aufgegeben und nicht Teil dieses Repos.

## Ziel

Ein eigenständiges Spiel: `nfsu.exe` startet auf dem XP-Testrechner (XP SP3) aus dem Spielverzeichnis, lädt die Original-Spieldaten und zeigt mindestens das Hauptmenü und ein fahrbares Rennen. Kein Code aus `Speed.exe` läuft, keine Hooks, keine Original-DLLs. Am Ende reicht es, `nfsu.exe` ins Spielverzeichnis zu legen (oder `Speed.exe` damit zu ersetzen) oder sie über einen Launcher mit `-data <spielverzeichnis>` zu starten.

Anspruch an den Code: gut wartbar, sauber, modern. Klare Module mit festen Grenzen, RAII für alle Ressourcen, Fehler als Ausnahmen mit lesbarer Meldung, jede Formatannahme mit Herkunft im Kommentar.

## Grundlage

Caliko06 hat `Speed.exe` statisch nach C übersetzt und dabei die Formate und Abläufe dokumentiert. Davon übernehmen wir nur das Wissen, nicht den übersetzten Code (der ist Maschinencode in C-Form und würde wieder die Exe brauchen). Gelesen im Klon von [Caliko06/need-for-speed-underground-browser](https://github.com/Caliko06/need-for-speed-underground-browser), Commit `78f6fc3`.

| Bereich | Quelle bei Caliko06 |
|---|---|
| Chunk-Format, Ladertabelle, alle Chunk-IDs | `docs/re/assets.md`, `tools/re/chunks.py` |
| Kompression JDLZ | `tools/census/jdlz.py` |
| Texturen (TPK) | `docs/re/assets.md` Abschnitt "Textures", `tools/re/tpk.py` |
| Modelle (Solids, Mesh, Vertex 36 Byte) | `docs/re/car_assets.md` Abschnitt 1 und 3 |
| Strecke, Kollision, Streaming, Route | `docs/re/track.md` |
| Fahrphysik | `docs/re/physics.md`, `accel.md`, `tuning.md` |
| Kamera | `docs/re/camera*.md` |
| Renderer, Effekte, Materialien | `docs/re/render.md`, `render_pc.md` |
| Spielablauf, Menüs (FEng) | `docs/re/gameflow.md`, `frontend_menu.md`, `mode_menu.md` |
| KI, Verkehr | `docs/re/race_ai.md`, `traffic*.md` |
| Ton | `docs/re/sound.md` |
| Namen je Adresse | `census/names.tsv` (7.584 Zeilen) |

Wo die Notizen nicht reichen, liegt das komplette Ghidra-Dekompilat im Klon (`census/ghidra/decomp_*.c`), nur zum Lesen.

## Technik

- C++17, CMake, Visual Studio 2022 mit Toolset v141_xp, Win32, statische Runtime, Windows SDK 7.1A. Mindestversion 5.01 (XP). Bauen: `pwsh -File tools/build.ps1`.
- Grafik: Direct3D 9 (`d3d9.dll`, auf XP mit DirectX 9.0c vorhanden). Kein D3DX: Matrizen und Texturladen selbst, DXT1/3/5 direkt als `D3DFMT_DXT*`.
- Eingabe: Win32-Tastaturnachrichten hinter `InputSource` (`game/player_input`), DirectInput 8 für Lenkräder und Pads kommt als zweite Quelle.
- Ton: DirectSound 8 (`DSOUND.dll`, nur Ordinal 11 = `DirectSoundCreate8`), eigener Mischer.
- Keine Abhängigkeit, die XP nicht hat (keine neueren CRT-DLLs, keine API ab Vista). Prüfen mit `dumpbin /imports` und `/headers` (siehe "XP-Prüfung").
- Spieldaten: Pfad per Kommandozeile oder das Verzeichnis der Exe. Lokale Teilkopie zum Entwickeln in `.local/game/`.
- Welt: rechtshändig, x vorn, y links, z oben (Kollision x/y eben). `Mat4::look_at` bildet sie auf den linkshändigen D3D-Ansichtsraum ab (x = vorn x oben), seit der Integration seitenrichtig und gleich `world_view_matrix`. Culling ist für Welt und Autos aus (world*.efx), die umgedrehte Wicklung stört deshalb nicht.

## Aufbau

Abhängigkeiten nur von oben nach unten: `app` → `frontend`, `hud`, `fx`, `game`, `scene`, `audio` → `physics`, `gfx`, `platform` → `assets` → `core`. `assets` und `physics` kennen kein D3D, `gfx` kennt keine Dateiformate, `game/race_simulation` läuft ohne Grafik. `media` (Filme) nutzt nur `audio` (EA-XA, Tonkopf) und `core`.

| Ort | Inhalt | Doku |
|---|---|---|
| `engine/core/` | `bytes.h`, `hash.h` (bStringHash), `file`, `log`, `math.h` (Vec3, Mat4 wie D3D) | |
| `engine/assets/` | Chunk-Baum, JDLZ, TPK, Solids, Sektionen (`scenery`, `scenery_lod`), Streaming-Tabellen (`track_stream`), Rennroute, Zonen, Marker, Streckenliste und Karriere (`track_data`), Kollision (`collision`), Teile-Datenbank (`car_parts`), Marker (`solid_markers`), Texturflags und Material | `module-race.md`, `module-collision.md`, `module-car_visual.md`, `module-world_render.md` |
| `engine/physics/` | `ground.h` (Vertrag GroundSource), `track_collision` (GroundSource, Wände, Kugelkontakte), `car_info` (CarTypeInfo 0x34600), `vehicle` (PhysicsMover 0x4774a0 mit RigidBody, Wheel, Suspension, Engine, DriveTrain), `dynamics_tables.h` | `module-collision.md`, `module-dynamics.md` |
| `engine/game/` | `route`, `race` (RaceManager), `ai_driver`, `player_input`, `race_simulation` (Integration ohne Grafik), `rubber_band`, `drift_scoring` (Drift-Wertung) | `module-race.md`, `module-vehicle.md`, `module-drift.md` |
| `engine/scene/` | `city` (Stadt nach den Regeln des Spiels), `world_view`, `world_effects` (Spiegelung, Scheinwerfer, Flares ohne D3D), `car_model` (car.efx, CarScene, CarPose), `chase_camera` mit `camera_*` (CubicCameraMover, Stoß, Sprungkamera), `free_camera` | `module-world_render.md`, `module-car_render.md`, `module-camera.md` |
| `engine/gfx/` | `device`, `texture_cache`, `shader`, `model` (Welt), `world_shaders`, `car_mesh`, `car_lighting` (Kugelflächen-Licht), `car_environment` (Cubemap), `car_skin` (Lackhaut) | `module-car_render.md`, `module-world_render.md` |
| `engine/fx/` | Geschwindigkeitsunschärfe, Postprocess, Partikel, Autoeffekte, Lichtschein, `race_effects` als Schnittstelle | `module-effects.md` |
| `engine/hud/` | Rennanzeige aus HUD_SingleRace.fng, Widgets, Zeitformat, Streckenkarte | `module-hud.md` |
| `engine/frontend/` | FEng-Pakete, Abspieler, Renderer, Schriften, Sprachtexte, Ablauf Hauptmenü → Quick Race → Strecke | `module-frontend.md` |
| `engine/audio/` | EA-XA, Strom- und Soundbänke, Mischer, DirectSound-Ausgabe | `module-audio.md` |
| `engine/media/` | Filme: EA-Behälter, MAD-Decoder, Takt, Dateinamen (ohne Windows und D3D) | `module-movies.md` |
| `engine/validation/` | D3D-freie Teile von `nfsu_validate` (Bestand, Dateiprüfung, Szenarien, PNG, Bericht) | `module-validation.md` |
| `engine/platform/` | `window` (Win32-Fenster, Tasten) | |
| `engine/config/` | `settings` (`nfsu.ini`), `game_folder` (Spielordner prüfen und finden), geteilt von Spiel, Launcher, Setup und Test | `installer.md` |
| `launcher/` | `re-nfsu-launcher.exe`: Einstellungen und Startschalter, Logik getrennt vom Fenster | `launcher.md` |
| `setup/` | `re-nfsu-setup.exe`: Installation pro Benutzer, Engine und Launcher als Ressourcen | `installer.md` |
| `winui/` | Fensterwerk von Launcher und Setup (Dialog, Testschalter, Ordnerwahl, Manifest) | `launcher.md` |
| `app/` | `nfsu.exe`: `main.cpp` (Hauptschleife, `-shot`), `mode.h` (Schnittstelle), `menu_mode`, `race_mode`, `viewer_modes` (track, car), `game_audio`, `options`, `wall_overlay` | dieses Dokument |
| `validate/` | `nfsu_validate.exe`: Offscreen-Rendering aller Autos und Strecken, Szenarien, Bericht | `module-validation.md` |
| `shaders/` | HLSL-Nachbauten der Original-Effekte (car, world*, filter, particle, flat), beim Bauen mit fxc zu vs/ps_2_0 | |
| `tests/` | `nfsu_test.exe`: alle Leser und Module gegen die echten Dateien | |
| `tools/` | `build.ps1`, `validate.ps1`, `shots.ps1` (jeder Modus mit `-shot`, PNG), `fetch-game.ps1`, `run-xp.ps1` | |

## nfsu.exe

```
nfsu.exe [-data <spielverzeichnis>] [-mode menu|race|track|car] [-track 1001] [-car RX7]
         [-paint GLOSS_L1_COLOR03] [-rim BBS_STYLE01_17_23] [-laps 2] [-tune 0..3] [-opponents 3] [-reverse]
         [-autodrive] [-testpilot] [-speed 0.1..20] [-turbo] [-debug] [-career <datei>] [-mute] [-background] [-walls] [-cam x,y,z,kurs,neigung] [-keys accept,accept,accept]
         [-quit <s>] [-shot <datei.bmp> [-shot-at <s>]] [-fixed-dt <s>]
         [-window windowed|borderless|exclusive] [-res 1280x960] [-integer 0|1] [-borders blur|black]
         [-skipintro | -intro] [-movie <name>]
```

`-tune` setzt alle elf Leistungspfade (Gewicht, Fahrwerk, Motor, Turbo, Nitro, ECU, Getriebe, Reifen, Bremsen, Spoiler, Bodeneffekt) auf eine Stufe, wie BuildCarPhysicsInfo 0x575960 sie aus den Tabellen des CarTypeInfo-Satzes baut; die KI übernimmt die Stufen. Im Menü wählt man nach der Strecke das Auto (MU_QuickRaceCarSelect.fng über GarageMain.fng, Auto in 3D mit Frontend-Licht) und mit C die Stufen der neun Leistungspfade (MU_PerformanceStats.fng); Auto und Stufen gehen ins Rennen, die KI übernimmt die Stufen.

`-fixed-dt` setzt eine feste Schrittweite: Die Zeit zählt Bilder mal Schritt statt Uhrzeit, so liefern Läufe mit `-shot` Bild für Bild dasselbe (Pixelvergleich nach Shader-Änderungen).

| Modus | Inhalt | Tasten |
|---|---|---|
| `menu` (Standard) | Hauptmenü aus `FrontB.lzc`, QUICK RACE → Modus → Strecke, Enter startet das Rennen. Nach dem Ziel (6 s) oder mit der Rücktaste geht es zurück ins Menü. GO UNDERGROUND führt in die Karriere (siehe `docs/module-race.md`, Abschnitt Karriere). Scheitert das Menü beim Laden, gibt es eine Fehlermeldung (mit `-debug` startet `race`) | Pfeile, Enter, Rücktaste |
| `race` | Strecke mit Stadt, Himmel, Straßenspiegelung und Scheinwerfern, Autos mit car.efx und Fahrphysik nach PhysicsMover, Verfolgerkamera nach CubicCameraMover, Unschärfe, Qualm, Lichtschein, Rennanzeige (HUD), bis zu 3 KI-Gegner, Countdown, Runden, Platz, Falschfahrt, Zurücksetzen, Motor- und Musikton. Der Stand aller Autos und die Bildzeit alle 5 s in `nfsu.log` | Pfeile fahren, Umschalt Handbremse, A/Z schalten, C Kamera, B oder Strg Rückblick, R zurücksetzen (Tabelle 0x702c98) |
| `track` | Stadt einer Strecke mit freier Kamera, Spielerauto steht am Start. `-walls` zeichnet die Kollisionswände, `-cam` setzt die Kamera | W/A/S/D, Q/E, Pfeile, Umschalt |
| `car` | ein Auto zum Ansehen, Kamera kreist | Pfeile |
| `movie` | Filme aus `Movies/` (Vorspann, Story, `-movie <name>`), danach der Folgemodus (`module-movies.md`) | Esc, Enter, Mausklick überspringen |

`-autodrive` lässt die KI das Spielerauto fahren, `-keys` drückt Menütasten im Abstand von 0,8 s. Beides dient Läufen ohne Tastatur.

`-testpilot` ist eine Prüfhilfe und kein Fahren: Das Spielerauto gleitet mit festen 55 m/s (rund 200 km/h) auf der geglätteten Route (`Route::smooth_at`), Höhe aus dem Boden der Streckenkollision, ohne Physik und ohne Wände. Es gewinnt so jedes Rundstreckenrennen, damit Karriere, Ergebnis und Freischaltung ohne Hängenbleiben laufen. `-speed` lässt die Spielzeit schneller laufen (8 heißt achtfach, die Physik rechnet weiter in festen Schritten). Mit `-testpilot` laufen die Seiten nach dem Rennen nach 2 s Spielzeit allein weiter (im Turnier "Next Race"), und die Tastenfolge aus `-keys` geht im nächsten Menü weiter. Beim Driften verliert der Prüfpilot. Beleg: `nfsu.exe -mute -testpilot -speed 8 -career .local/test-career.txt -keys up,accept,accept,accept,accept,accept,accept,accept -quit 120` startet eine neue Karriere (Bargeld 500), gewinnt die Events 1 und 2 und verbucht 1500. Ein Lauf von Event 1 mit `-autodrive` endete auf Platz 4 in 5:12. `-turbo` (ab 06.12.2026) rechnet mit festem Schritt ohne zu zeichnen und damit ohne VSync, gezeichnet wird nur für `-shot`: 100 s Spielzeit in 14 s, mit `-speed 4` 120 s in 4 s.

Im Rennen öffnet Escape das Pausemenü (MU_Pause_PC.fng: Resume Race, Restart, Options, Leave Race; Options fehlt noch), nach dem Ziel kommt das Ergebnis (PostRaceResults.fng, Enter geht ins Menü). In den anderen Modi schließt Escape das Fenster. Läufe mit `-shot` oder `-quit` zeigen bei Fehlern kein Meldungsfenster, der Fehler steht in `nfsu.log`.

### Anzeige

Gleiches Verhalten wie in den anderen Nachbauten (re-playbook HANDBUCH.md Abschnitte 4 bis 8, 10 und 18; Namen wie in re-sacredgold).

- **Fenstermodi:** Fenster mit Rahmen, randlos über den ganzen Monitor (`WS_POPUP`, Vorgabe für Vollbild) oder exklusives Vollbild von Direct3D 9 (nächster Modus in X8R8G8B8 in Monitorgröße, lehnt der Treiber ab: randlos). Alt+Enter schaltet zwischen Fenster und Vollbild um; die Eingabetaste kommt dabei im Spiel nicht an. Vor jedem Umschalten gibt der Modus seine D3DPOOL_DEFAULT-Ziele frei. `app/display.*`, `Window::set_windowed/set_borderless/set_popup`, `Device::set_windowed/set_exclusive`.
- **Oberfläche:** Menü, HUD und Streckenkarte rechnen auf dem virtuellen 640x480-Schirm des Originals. Er liegt mit einem Faktor für beide Achsen mittig im Bildpuffer (`ui_rect` in `engine/gfx/viewport.cpp`, Test `viewport_ui_rect`). Ganzzahlig (Vorgabe): auf den nächsten ganzen Faktor runden, solange höchstens etwa 10 % über den Rand ragen, sonst abrunden; würde das Abrunden um mehr als ein Viertel verkleinern, bleibt der Faktor gebrochen (25-%-Grenze). 1920x1080 ergibt 2 (1280x960), 1600x900 ergibt 2 (ragt 30 Zeilen oben und unten über), 1024x768 bleibt bei 1,6. Die 3D-Welt im Rennen zeichnet immer in voller Auflösung.
- **Ränder:** Das Menü liegt ganz im 4:3-Rechteck, auch das Auto der Autowahl (Viewport auf den sichtbaren Teil, Sichtwinkel im Verhältnis kleiner). Außen unscharf (sichtbarer Teil über 160x120 auf 32x24 verkleinert, gestreckt, mit Grau 96 abgedunkelt) oder schwarz (`engine/gfx/border_fill.*`, eigene Festlegung wie re-sacredgold). Im Rennen gibt es keine Ränder.
- **Maus:** Im Rennen (nicht in Pause und Ergebnis) bleibt der Zeiger in der Zeichenfläche (`ClipCursor`, je Bild neu) und ist dort ausgeblendet (`WM_SETCURSOR`). Frei in Menü und Ansichten, bei Alt-Tab, Verkleinern und Fokusverlust (`Window::set_mouse_capture`, `Mode::captures_mouse`).
- **nfsu.ini** neben der Exe: `window` (Modus beim Start), `fullscreen` (wohin Alt+Enter schaltet), `width`/`height` (Fenster), `integer`, `borders`, `skip_intro` (Intro-Filme überspringen, Vorgabe 1; Schalter `-skipintro` bzw. `-intro`). Das Lesen und Schreiben liegt in `engine/config/settings.cpp`, unbekannte Schlüssel bleiben erhalten. Das Spiel schreibt die Anzeigewerte beim Umschalten und Beenden. Mit `skip_intro = 0` läuft vor dem Menü der Vorspann (`module-movies.md`). Ohne Datei: Fenster mit dem größten Vielfachen von 640x480, das auf die Arbeitsfläche passt (1080p: 1280x960). Die Kommandozeile geht vor.
- **Hintergrundmodus** (`NFSU_BACKGROUND=1`, `-background`, immer bei `-shot` und `-quit`; `engine/core/background.h`): Fenster minimiert ohne Fokus (D3D9 zeichnet in den Bildpuffer weiter, `-shot` liest ihn; Moduswechsel über `SetWindowPlacement`, nie `SW_RESTORE`), kein Vollbild, Alt+Enter wirkungslos, Maus nie eingefangen, kein Ton, keine Meldungsfenster, `nfsu.ini` weder gelesen noch geschrieben (Fenster 1024x768, Oberfläche nicht ganzzahlig, damit Testbilder gleich bleiben). `tools/build.ps1` setzt ihn für `nfsu_test`.
- **Automatische Tests** (`tests/test_display.cpp`, re-playbook HANDBUCH.md Abschnitt 22, unsichtbare Fenster, Eingaben per PostMessage, nie ClipCursor, nie exklusives Vollbild, synthetischer Inhalt ohne Spieldaten): `display_scale_table` (Faktortabelle mit 10-%-Regel und 25-%-Grenze), `display_window_modes` (Stil, Lage gleich rcMonitor, zurück mit alter Zeichenfläche, Moduswahl ohne Wechsel), `display_alt_enter_and_keys` (einmal umschalten, gehalten nicht, Enter keine Taste, WM_SYSCHAR verschluckt, Enter allein bleibt Taste, Fokusverlust löscht alle Tasten), `display_mouse_capture_decision` (Mausfang als reine Entscheidung `Window::capture_decision`, frei beim Ziehen), `display_borders` (Bildkante bei x=320, unscharf getönt und dunkler, schwarz 0), `display_device_reset` (Textur nach Reset im Bild), `display_background_foreground` (Vordergrund unverändert). Schrift: `frontend_glyph_uv` (alle 985 Zeichen: Abgriffe nur auf Glyphe und leerem Rand). Nicht zutreffend: Maus zurückrechnen, Mausrad, Kamera mit der Maus (die Oberfläche hat keine Maus). Nur von Hand prüfbar: exklusives Vollbild am echten Monitor, XP.

## Meilensteine

Jeder Meilenstein endet mit einem Lauf auf dem XP-Testrechner und einem Screenshot. Die in den Dokus genannten Bilder liegen im eigenen Bilderordner, nicht im Repo (sie zeigen Spielgrafik).

| Nr | Inhalt | Fertig, wenn |
|---|---|---|
| 1 | Fenster, D3D9-Gerät, Chunk-Leser, JDLZ, TPK, ein Auto-Modell mit Texturen, Kamera dreht um das Auto | RX7 steht texturiert im Fenster auf dem XP-Testrechner |
| 2 | Strecke: Sektionen aus `STREAML1RA.BUN` (0x80034100) mit Platzierungen und Solids, freie Kamera | ein Stück Olympic Square ist zu sehen |
| 3 | Kollision (0x34130..34), Auto fährt mit einfacher Physik auf dem Boden, Verfolgerkamera | Auto lässt sich mit der Tastatur über die Strecke fahren |
| 4 | Physik nach `physics.md`, Route und Runden (0x34148/49), Zeitmessung | eine Runde wird gezählt |
| 5 | Ton (Motor), DirectInput, Gegner auf der Ideallinie | Rennen gegen KI bis zum Ziel |
| 6 | Hauptmenü aus den FEng-Paketen (0x30203/0x30210), Streckenwahl, Rennen starten | vom Menü ins Rennen und zurück |

## Stand Runde 1 (30.11.2026, Integration der acht Pakete auf dem Entwicklungsrechner)

Alle Läufe dieses Stands auf dem Entwicklungsrechner (Windows 11, RTX 3090). Auf dem XP-Testrechner (XP) ist der Stand nach der Integration noch nicht gelaufen; die XP-Tauglichkeit ist nur über die Importe und den PE-Kopf geprüft.

| Nr | Stand |
|---|---|
| 1 | erledigt, auf dem XP-Testrechner gelaufen (Screenshot `nfsu-20261130-153153.png`). Seit car_visual: Serienauto aus der Teile-Datenbank mit Rädern, Lack aus Lackteil und DOORLINE, Fenster und Lichter über die Texturumleitung (`20261130-165722-nfsu-car.png`) |
| 2 | erledigt auf dem Entwicklungsrechner: Stadt mit Streckendaten (Sektionswahl über Grenzpolygone 0x446400, Detailstufen, Himmel, Straße mit richtigem Alpha), seitenrichtig (`20261130-165722-nfsu-track.png`). XP-Testrechner offen |
| 3 | erledigt auf dem Entwicklungsrechner: Streckenkollision aus TRACKB, Fahrphysik nach PhysicsMover, Verfolgerkamera, Wände über Kugelkontakte (`20261130-165722-nfsu-race-start.png`, `-race-1102.png`). Mit der Tastatur auf dem Entwicklungsrechner nicht gefahren (Läufe ohne Tastatur), Fahrt über `-autodrive` |
| 4 | erledigt auf dem Entwicklungsrechner: Runden und Ziel werden gezählt. Headless (`race_sim_1001_circuit`): vier Autos fahren eine Runde 1001 ohne Rücksetzung, Ziel nach 152 bis 202 s. Im Spiel (`nfsu.exe -mode menu -keys accept,accept,accept -autodrive -laps 1`): ECLIPSE 2:31.89, CIVIC 2:37.64, FOCUS 2:41.14, RX7 3:22.36 |
| 5 | teilweise: Rennen gegen drei KI-Gegner bis ins Ziel (siehe 4), Motorschleife mit Tonhöhe nach Drehzahl und Rennlied über DirectSound (Log `Ton: Motor Familie 1`), noch nicht angehört. DirectInput fehlt. Die KI ist eine eigene Routen-KI, nicht die Straßennetz-KI des Spiels |
| 6 | erledigt auf dem Entwicklungsrechner: Hauptmenü → QUICK RACE → CIRCUIT → Market Street → Rennen 1001 → nach dem Ziel zurück ins Hauptmenü, belegt im Log `20261130-nfsu-menu-race-menu.log` und den Bildern `-menu.png`, `-menu-track.png`, `-menu-race.png` |

Bilder dieses Stands: `20261130-165722-nfsu-*.png` (car, car-skyline, track, track-walls, menu, menu-track, default, race-start, race-drive, race-1102, menu-race), erzeugt mit `pwsh -File tools/shots.ps1 -Copy <ordner>`.

## Integration Runde 1 (30.11.2026)

Acht Pakete aus parallelen Worktrees, nacheinander mit `git merge --no-ff` auf master: collision, vehicle, car_visual, world_render, race, frontend, audio, validation. Textkonflikte gab es keine, aber diese Bruchstellen:

| Befund | Beleg | Lösung |
|---|---|---|
| world_render (`assets/track_stream`) und race (`assets/track_data`) hatten je ein `nfsu::TrackInfo` mit `load_track_infos`, LNK2005. Dazu deutete world_render +0x74 als Himmels-Hash, race und frontend als Modusmaske | Linkerfehler nach dem Merge von race | eine Fassung in `track_data` (mehr Felder, +0x74 Modusbits). Die Merges von frontend, audio und validation liefen vor diesem Fix, der Bau dazwischen war rot |
| `Mat4::look_at` spiegelte die Welt links/rechts | world_render (SGN_SPEEDLIMIT45), car_visual (Bildtest mit Spiegelmatrix) | `look_at` wie `world_view_matrix`, Test `Mat4::look_at gleich world_view_matrix`, Spiegelmatrix im Autotest entfernt |
| Echte Wände (Flag 2) erreichte die Fahrphysik nicht: `GroundSource` liefert nur Boden, `Vehicle` hatte keinen Weg für Kontakte von außen | module-collision.md, module-vehicle.md "Wände wirken nur, solange das Auto aufliegt" | `Vehicle::resolve_contact`, zwei Kugeln je Auto (vorn, hinten, r = 1 m), nur der tiefste Kontakt je Kugel |
| Die Route läuft an Kurven über den Gehweg und an Parks bis rund 35 m quer durch Flächen ohne Boden (1001 bei 2108..2236 m), auf geteilten Straßen über den Mittelstreifen. Die KI fuhr in Wände | Sichtprüfung `-walls` auf 1102 bei (1443, -290): Wände liegen genau auf dem Gehweggeländer, Routenknoten 4 dahinter | `AiDriver::build_line`: je 2 m die kleinste seitliche Verschiebung bis 40 m, die Boden hat, 1,6 m von Wänden entfernt und vom vorigen Punkt ohne Wand erreichbar ist; dazu Sichtprüfung des Zielpunkts |
| `Vehicle` blieb an einer steilen Bodenkante (eigene Regel `is_wall` des Kollisionsmoduls) für immer stehen, wenn es davon wegfuhr | 1001 bei (1414, -925): Position fest, Tempo wächst | nur zurück auf die alte Stelle, wenn das Auto in den Hang hinein fährt |
| Im Countdown legte die Automatik bei Bremse und Stillstand den Rückwärtsgang ein, Autos fuhren rückwärts | Log: bei LOS alle Autos in Gang -1 mit bis 35 km/h | Countdown hält mit der Handbremse |
| Szenario `rennstart_1001` erwartete 423 Sektionen, `City` ohne Strecke lässt seit world_render die 17 Rennüberlagerungen 2601..2699 weg | nfsu_validate: "ist 406" | Erwartung 406 mit Begründung |

Eigene Regeln der Integration (nicht aus Speed.exe) stehen in `engine/game/race_simulation.h`: Wandkontakt über Kugeln, Handbremse im Countdown, KI-Linie und Sichtprüfung, Zurücksetzen festgefahrener KI-Autos (8 s ohne 10 m Weg, auf den Routenpunkt 30 m voraus). Rückwärts fährt die KI über die Bremse, weil die Automatik in `vehicle.cpp` erst bei Stillstand und Bremse den Rückwärtsgang einlegt und dann Gas und Bremse tauscht.

## Runde 2: Nachbau nach dem Original (30.11.2026)

Ziel: Fahrgefühl, rollende Bewegungen, Grafik und Effekte exakt wie im Original, nach dem Dekompilat von Caliko06 (`census/ghidra/decomp_*.c`), eigenem Disassembly des Speicherabbilds und den entschlüsselten Original-Shadern (`.local/game/fx/*.efx`, XOR 0xAA, nicht im Repo). Sechs Pakete aus parallelen Worktrees, nacheinander mit `git merge --no-ff` auf master: dynamics, camera, car_render, world_render, effects, hud, danach in einem eigenen Schritt verdrahtet. Einzelheiten, Belege und Vermutetes je Paket: `module-dynamics.md`, `module-camera.md`, `module-car_render.md`, `module-world_render.md`, `module-effects.md`, `module-hud.md`.

### Bruchstellen beim Zusammenführen

Textkonflikte gab es keine. effects und hud wurden ohne Bau dazwischen gemergt, der Bau danach war grün.

| Befund | Beleg | Lösung |
|---|---|---|
| camera ergänzte die senkrechte Geschwindigkeit aus der Höhenänderung je Bild, weil das alte `Vehicle` nur waagrecht lieferte. Seit dynamics ist `velocity()` die 3D-Geschwindigkeit des Körpers (car+0x70) | `camera_target.h` `velocity_horizontal_only` | aus |
| Test `chase_camera_follow` erwartete das Auge genau 1,7 m über dem Auto und waagrechten Blick. Mit dynamics nickt die Karosserie beim Beschleunigen; am Boden behält die Blickrichtung die Neigung aus Achse und Fahrtrichtung (0x48b530, abgebaut wird sie nur in der Luft) | Lauf: Neigung 0,52 Grad, Auge 1,65 m | Prüfung auf Neigung unter 2 Grad und Höhe 1,7 ± 0,1 m |
| `game_projection` zweimal: camera (y oben, Spieleransicht) und world_render (Rohform von 0x40dd00 mit y unten für den Scheinwerfer), LNK2005 | Linkerfehler nach dem Merge von world_render | world_render-Fassung heißt `game_projection_ydown` |
| Straßenlampen zweimal: City (0x544f30 mit Sektionswahl 0x544e90) und effects (alle Lampen bis 200 m) | beide Integrationsnotizen | nur City zeichnet sie; `RaceEffects` bekommt kein `set_track` und zeichnet nur den Schein der Autolichter |
| `City::draw` zeichnet die Autos über den Rückruf `draw_cars`, die Unschärfe muss nach der Welt und vor den Autos laufen (0x409580) | `scene/city.h`, `fx/race_effects.h` | `fx->after_world()` als erste Zeile im Rückruf |
| Drei Besitzer von D3DPOOL_DEFAULT-Zielen: Cubemap, Spiegelziel, Szenen- und Unschärfeziele. Ein Reset bei Größenänderung oder verlorenem Gerät scheitert, solange eines lebt | `car_environment.h`, `city.h`, `race_effects.h` | `Mode::release_device_resources()`, `main.cpp` ruft es vor `Device::resize` und bei `D3DERR_DEVICENOTRESET`; City behält ihr Spiegelziel (`keep_device_resources(true)`). Ohne Lauf geprüft, `-shot` löst kein Reset aus |
| Rücklicht-Schein und Bremslicht brauchen die Bremse jedes Autos, auch der KI | Integrationsnotiz effects | `SimRacer::last_controls` (Eingaben des letzten Physikschritts) |

### Bildreihenfolge im Rennen

`RaceSession::draw` (`app/race_mode.cpp`) nach RenderFrame 0x40a580 und RenderFrameMain 0x409580 auf Grafikstufe 3:

1. Cubemap der Autos: sechs Seiten 128 x 128 aus der Kamera (0x40b340, 0x40ad60), nur die Welt (0x40967c..0x40975d).
2. Szenenziel wählen und löschen (0x40a890, SceneRTSelect 0x40abd0).
3. `City::draw`: Straßenspiegelung 320 x 240 mit gespiegelten Autos (Ansicht 4, 0x408410, 0x445ec0), Himmel, Welt mit Scheinwerfer des Spielerautos (Ansicht 8, 0x40a140, 0x4100a0), dann im Rückruf die Geschwindigkeitsunschärfe 0x40cd40 und die Autos, danach die Lampen-Flares ohne Tiefe (0x544f30).
4. Partikel 0x404110 und Lichtschein der Autolichter 0x56d8d0/0x5447c0.
5. Szene in den Bildpuffer (0x40a6b6), dann Wände (`-walls`) und die Rennanzeige (Hud::RenderPass 0x409cd0, TrackMap::Draw 0x58e810).

Je Bild davor: Eingabe, Simulation mit `dt * time_scale()` (Zeitlupe 0.4 der Sonderkameras, 0x42da40), Kamera, Effekte (Weltschritte 1/60 s), HUD-Zustand.

### Was jetzt wie im Original ist

| Modus | Nach dem Original (Adressen in Speed.exe 1.4) | Eigenes oder vermutet |
|---|---|---|
| `race` Fahren | PhysicsMover 0x4774a0 mit n = int(dt / 0.0044) + 1 Teilschritten (0x46aa40), starrer Körper mit Impuls und Drehimpuls (0x585410, 0x585810), vier Federbeine mit Bodenabfrage, Feder, Dämpfer, Stabilisator und Vorspannung (0x588580, 0x477100), Radlast 0x586f10, Raddrehung 0x587170, Reifen mit Haft- und Gleitzweig, Seitenkrafttabellen und Reibkreis (0x587330, 0x587740, 0x587830), Längskräfte 0x478570, Motor mit Begrenzer (0x46cff0, 0x46ca90), Antriebsstrang mit Kupplung, Sperrdifferenzial und Automatik (0x46db60, 0x46e5b0), Pedale mit Rückwärtsgang 0x461a60, Ackermann-Lenkung und Lenkgrenzen (0x588240, 0x460a80, 0x460de0). Wanken, Nicken und Einfedern entstehen aus der Physik (Wanken in der Kurve 1,80 Grad, aus Federn und Stabilisator gerechnet 1,76 Grad) | Wandreaktion (Stoß am Eckpunkt, Stoßzahl 0.2, Reibung 0.3), Startzustand Leerlauf mit offener Kupplung, Belag immer Asphalt |
| `race` Autos | car.efx Technik `car` als vs/ps_2_0, Kugelflächen-Licht aus den sieben Studiolichtern der Renntabelle 0x6f3e78 (0x5416e0, 0x541bf0, 0x541fc0, 0x542e40) mit Lichtrahmen aus 0x40b780, Materialkonstanten 0x40fae0 mit Flag-Regel 0x80/0x100, Zustände 0x40f3d0, Cubemap 128 A8R8G8B8 / D24S8 (0x40b340) aus der Stadt, Lackhaut mit GLOSS-Maske und Türlinie (0x5a9ce0), Schatten <AUTO>_SHADOWIG als 4x4-Gitter (0x56dc30). Räder aus der Physik: Lenkwinkel je Rad, Drehwinkel (wheel+0x24), Einfederung (Suspension+0x1c); Karosserie aus `Vehicle::world_matrix` | Radachsen der Schnittstelle (FUN_0042a120 nicht gelesen), Mischgewichte der Lackhaut, Schatten auf einer Ebene statt Bodenabfrage, keine Vinyls, keine Laternen im Autolicht |
| `race` Welt | world*.efx Technik 0 (0x40e180), Effektwahl je Mesh (0x40c890, 0x40c910), Straßenspiegelung 320 x 240 mit Flags 0x858 und Autos, Scheinwerferkegel mit Textur HEADLIGHTS und Rampe (0x40e560), Lampen-Flares mit Ausblendung 32000..40000 (0x5447c0, 0x5443f0), UV-Verschiebung (0x40ec20, 0x40ec90), Texturanimation 0x545ea0 | Zuschauer ohne Knochenanimation, Zeitbasis der Animation vermutet |
| `race` Kamera | CubicCameraMover 0x48bcb0 mit Hermite-Nachführern 0x593d40 für Sichtfeld, Auge, Blickpunkt und Blickrichtung, Zeiten aus tTable 0x705c70, Nachziehen beim Beschleunigen (über 4 Bilder gemittelt, 0x48ec00), Nachhängen in Kurven (0x705b20), Nivellierung in der Luft, Wandprüfung 0x4838e0, Projektion 0x40dd00 mit festem waagrechtem Feld (4:3: 64,9 Grad senkrecht), Kamerastoß 0x575200/0x575040, Sprung- und Crashkamera mit Zeitlupe (0x426930, 0x429cf0, 0x42da40), Rückblick (Ereignis 0x76, Taste B oder Strg), Ansichtswechsel fern, nah, Haube (0x42e020) | Standpunkt und Sichtfeld der Sprungkamera, Crashkamera ohne Stoßimpuls zwischen Autos |
| `race` Effekte | Geschwindigkeitsunschärfe 0x40cd40 (ab 25 m/s, voll ab 125 m/s, t höchstens 0.65, Kette 0x40d370, 0x40d090, 0x40d6e0), Szenenziel ohne Halbpixel-Ausgleich (0x40a580), Partikelsystem 0x402d30/0x403a60/0x404110 mit den 90 Definitionen aus Chunk 0x35021, Reifenqualm, Spritzer und Fehlzündung nach 0x4286a0/0x569a00 mit Oberflächentabelle 0x6ef2d0, Lichtschein der Autolichter aus den Markern (0x56cc40, 0x56d8d0) | Stoßfunken fehlen (kein Wandereignis aus der Simulation), Belag je Rad immer ROAD, Schlupf-Einheit vermutet |
| `race` Anzeige | HUD_SingleRace.fng aus INGAMEB.BUN mit Originaltexturen und -schriften: Sichtbarkeitsmaske (0x4a8e40, 0x4a9540, 0x42e620), Drehzahlmesser 0x4a0f50/0x4a0ea0, Tacho und Gang (Tabelle 0x6fb7b0), Runden und Rundenzeiten 0x4a1820 mit FormatRaceTime 0x586580, Platz 0x4a01a0, Countdown 3/2/1/GO (0x434d10, 0x434dd0, 0x4a8000), Falschfahrt 0x4a3c60, Rennende 0x4a7d60, Karte 0x58e810 mit Modustabelle 0x5912b0 | Mischung der Karte (MODULATE2X) und Symbolausrichtung vermutet, Startlinie = erster Startplatz statt Rennen +0x554/+0x558, Uhr beginnt bei 1 s (0 heißt im Spiel "nicht gesetzt"), keine Nitroanzeige |
| `track` | Welt wie im Rennen mit Spiegelung (das stehende Auto gespiegelt) und Scheinwerfer des stehenden Autos, Auto mit car.efx, Rennlicht und Cubemap aus der Stadt | freie Kamera, Projektion `Mat4::perspective` mit 0,9 rad |
| `car` | car.efx mit Frontend-Lichttabelle 0x6f3e18 und Schatten _SHADOWFE | ohne Cubemap (keine Garage als Welt, entspricht Grafikstufe 0), Kamera und Hintergrund eigen |
| `menu` | unverändert seit Runde 1 | |

Weitere Abweichungen der Integration: In die Cubemap-Seiten kommt die Welt ohne Straßenspiegelung und Scheinwerfer und ohne Partikel und Schein (im Original laut 0x409580 Welt, Partikel und Lichtschein). Gespiegelte Autos haben keinen Schatten. Schaltlicht nur ohne Automatik (Spieler +0x23). Der Fenstertitel zeigt nur noch die Strecke, der Stand steht weiter alle 5 s in `nfsu.log`, dazu die mittlere Bildzeit.

Bilder: `runde2-integration-*.png` (car, car-skyline, car-golf-8s, track, track-walls, menu, menu-track, default, race-countdown, race-start, race-drive-10, -25, -45, -70, menu-race, race-1102, qualm-1102-17s, qualm-1102-19s). Bilder der Paket-Worktrees vor dem Entfernen gesichert unter `runde2-worktree-shots/paket1..6/`, erzeugt mit `pwsh -File tools/shots.ps1`.

## Prüfung

| Prüfung | Ergebnis (30.11.2026, Entwicklungsrechner, Stand Runde 2) |
|---|---|
| `pwsh -File tools/build.ps1` | baut `nfsu.exe`, `nfsu_test.exe`, `nfsu_validate.exe` unter `/W4 /WX`, nach jedem Merge gebaut (effects und hud zusammen) |
| `nfsu_test.exe .local/game` | BESTANDEN: 140 Fälle, 962 Prüfungen, 0 Fehler. Darin die KI-Rennen 1001 (`race_sim_1001_circuit`) und 1102 (`race_sim_1102_sprint`) bis ins Ziel und 150 s Kamerafahrt auf 1001 (`camera_race_sim_1001`: 13 Kamerastöße, keine Sprungkamera, aber Ruck Auge-Auto bis 1,56 m, siehe offene Punkte) |
| `pwsh -File tools/validate.ps1` (8 Instanzen, 10 s) | 254 Dateien, 360 Bilder, 2 Fehler (beide bekannt: `STREAML1RX.BUN` TRN_GUARDRAIL_01, Strecke 1099), 49 Warnungen, gleich wie Runde 1. `nfsu_validate` zeichnet Autos noch über gfx/Model ohne car.efx |
| `pwsh -File tools/shots.ps1` | alle 17 Läufe Exit 0 mit Bild, angesehen: Countdown "2" in der Mitte, Rennen mit `-autodrive` nach 10, 25, 45 und 70 s (Spiegelung der Autos auf nasser Straße, Scheinwerferkegel, Lampen-Flares, Rennanzeige mit Karte), 1102 im Drift mit sichtbarem Wanken und Spiegelung der Stadt in der Heckscheibe, 1102 nach 17 und 19 s mit Reifenqualm (Qualmstärke im Log bis 0.55, Schlupf bis 53 m/s) und WRONG WAY. Die helle Fläche der Karte ist kein Zustandsleck: über der Füllfarbe des HUD-Tests (0xff203040) vor `hud->draw` sieht die Anzeige aus wie `runde2-hud-drive1.png` |
| Bildzeit im Rennen | CPU je Bild (02.12.2026, Messung in der Hauptschleife): Update 0,2 ms, Zeichnen 2 ms, Cubemap davon rund 1 ms. Die 22 bis 26 ms stecken ganz im Present: Die Sitzung läuft über einen Remote-Anzeigeadapter mit 32 Hz, VSync bremst auch das Menü (0,15 ms Zeichnen) auf 22 ms. Die Bildzeit im Log taugt auf dem Entwicklungsrechner so nicht als Leistungsmaß |
| Menü → Rennen → Menü | `nfsu.exe -mode menu -keys accept,accept,accept -autodrive -laps 1`: ECLIPSE 2:29.77, FOCUS 2:32.74, RX7 2:37.46, CIVIC 2:39.68, danach zurück ins Hauptmenü, Exit 0 |

### XP-Prüfung

`dumpbin` aus `MSVC/14.16.27023/bin/Hostx64/x86` (`/headers` braucht `mspdbcore.dll` aus `Hostx64/x64` im PATH):

| Exe | Importe | Betriebssystem/Subsystem |
|---|---|---|
| `nfsu.exe` | `d3d9.dll`, `DSOUND.dll`, `KERNEL32.dll`, `USER32.dll` | 5.01 / 5.01, Windows GUI |
| `nfsu_test.exe` | `d3d9.dll`, `DSOUND.dll`, `KERNEL32.dll`, `USER32.dll` | 5.01 / 5.01, Konsole |
| `nfsu_validate.exe` | `d3d9.dll`, `KERNEL32.dll`, `USER32.dll` | 5.01 / 5.01, Konsole |

Die 110 importierten Funktionen von `nfsu.exe` enthalten keine der geprüften Vista-Funktionen (GetTickCount64, SRW-Locks, Condition Variables, `*Ex`-Varianten von CreateEvent, InitializeCriticalSection, CompareString, FlsAlloc, LocaleName-Funktionen). Shader sind vs/ps_2_0; der XP-Testrechner (GeForce 7800) kann das, gelaufen ist der Stand dort nicht.

## Offene Punkte

Nach Wichtigkeit. Einzelheiten in den Moduldokus.

**Lauf auf XP**
- Runde 1 und Runde 2 sind auf dem XP-Testrechner nicht gelaufen (`tools/run-xp.ps1`): ps_2_0 auf der GeForce 7800, D3DRS_BLENDFACTOR (Fähigkeit D3DPBLENDCAPS_BLENDFACTOR wird nicht geprüft), Bildzeit mit Cubemap, Ton.
- Reset bei Größenänderung und verlorenem Gerät ist verdrahtet, aber nicht ausgelöst worden.

**Fahren und KI**
- Wandstoß nach Contact::ResolveImpulse 0x46bae0 (Werte von CarCollisionBody), die Kontaktsuche ist eigen (Kugeln statt GJK, `module-dynamics.md`). Autos stoßen sich mit demselben Stoß (Kontaktsuche eigen); Crashkamera ab Stoß 35 angeschlossen, Stoßfunken fehlen.
- Gummiband der KI nachgebaut (0x44bd10, 0x44c010, Tabelle RacerAITuning 0x34b00, Wirkung 0x479160 auf Motormoment und Reifengrenzen; `engine/game/rubber_band.h`), Können der KI fest 4. Nitro mit Tuning-Stufe (`-tune`, Taste Leertaste oder N): Tank CarState+0x3b0..+0x3bc, Zünden 0x4654f0, Brennen bis zum Rest (0x4286a0), Zuschlag Kurve mal Stärke im Motor 0x46cff0; die KI zündet nach 0x44cac0 (vier Räder am Boden, ab Gang 2, Wartezeit je Können aus RacerAITuning). Drift-Wertung (DriftManager 0x43e310, Driftposten, Rangliste mit drei Wertungsgegnern über die Zonen Typ 6, HUD_Drift.fng, Ergebnis; ohne Belag 3 und Zusatzposten, `module-drift.md`). Drift- und Dragphysik nach Rennart (`-event drift|drag`, aus dem Menü durchgereicht, `-difficulty 0..2`): Mischzeile 0x473fc0 in 0x57f2b0, Gierdämpfung 0x479350, Drag-Nicken 0x479290, Nitrostoß im Drag, Gegenlenktabelle je Art. Lenkhilfskraft 0x42a860, Motorwackeln 0x46ccc0 fehlen. Startimpuls 0x479640 und Leistungsklasse (RideInfo+0x424) sind nachgebaut (`module-dynamics.md`); die Lücke SKYLINE 0-60 mph (4,38 s) bleibt, der Impuls greift beim Allrad nicht. Dragrennen sind spielbar (Spurwechsel, Handschaltung mit Bewertung, Motorhitze, Gegner, HUD, Statistik; `module-drag.md`).
- Startzustand in `Vehicle::reset` (Leerlauf, Kupplung offen) ist vermutet; Rennen 1102 hängt daran. Die KI ist eine eigene Routen-KI, noch auf das alte Fahrmodell abgestimmt (fährt auf 1001 durch den Park).
- Im Stillstand ein Zittern von etwa 0,03 m/s (Ruhedämpfung wie im Original, Vergleich auf dem XP-Testrechner offen). Belag je Rad aus der Kollision mit den Reibwerten der Tabelle 0x6ef2f0 (nur Belag 8 und 9 weichen von 1 ab).

**Grafik**
- Lichtschein der Autos: Flare-Typ je Marker und Textur-Tabelle 0x72fa14 ungeklärt. LIGHTSTREAKS 0x409b70, Weltemitter (0x35020) und Smokeables fehlen.
- Autos: Vinyls, Abziehbilder, Neon fehlen; Laternen der Strecke (LightTree 0x5413e0) wirken nicht aufs Autolicht; Radmatrizen des Spiels (FUN_0042a120) nicht gelesen.
- Cubemap-Seiten ohne Partikel und Schein; Seitenkameras (0x40ad60) nicht gegen das Original geprüft.
- Zuschauer ohne Knochenanimation, kein echtes Streaming, Strecke 1001 vermisst 3 Texturen, 1201 60. Die Teststrecke 1099 lädt mit dem Streckenlader (39 Blöcke, Himmel, Start; 02.12.2026); nur das Laden der ganzen `STREAML1RX.BUN` über den alten Weg scheitert an TRN_GUARDRAIL_01.
- Bildzeit: Sektionswahl und Zeichenaufrufe nicht optimiert (Hüllbaum 0x34104 ungenutzt). Das Original zeichnet die sechs Cubemap-Seiten auch in jedem Bild (alle Ansichten fest aktiv, RenderViews_InitLists 0x40ac80). Echte Zahlen kommen erst vom XP-Testrechner.

**Kamera**
- Rückschritt durch dynamics: `camera_race_sim_1001` meldet einen Ruck Auge-Auto bis 1,56 m (21 Bilder über 5 cm) bei t = 77 s und 9 bis 10 km/h; ohne Wandprüfung 0,05 m. Im camera-Paket (altes Fahrmodell) waren es höchstens 8 cm. Ursache ist die Wandprüfung 0x4838e0 mit der neuen Bewegung des Autos; der Test gibt den Wert nur aus und prüft ihn nicht. `module-camera.md` nennt noch den alten Wert.
- Standpunkt und Sichtfeld der Sprungkamera vermutet (Straßenbreiten der Routenknoten nicht geladen), TrackCarCameraMover 0x485c00 fehlt, Rückspiegel 0x485300 fehlt.

**Anzeige, Eingabe, Oberfläche**
- HUD: Mischung der Karte (wirkt im Rennen als heller Kasten) und Symbolausrichtung vermutet, Rangliste fehlt.
- DirectInput 8 (`platform/joystick`, `JoystickSource`): erstes Spielgerät wie EZWheel 0x418e10/0x419220, Belegung eigen (X lenkt, Y Gas/Bremse, Knöpfe 0..6, Steuerkreuz), ohne Kraftrückmeldung und ohne Menüsteuerung; mangels Gerät auf dem Entwicklungsrechner nur die Zuordnung getestet (`input_joystick_mapping`). Exe importiert dafür DINPUT8.dll (auf XP vorhanden). Pause ohne Optionen (MU_PauseOptions_PC.fng), Ergebnis ohne PostRaceMenu/PostRaceStats.
- Frontend: Beschreibungszeile leer, Streckenwahl ohne Karte, Optionsmenüs fehlen. Autowahl und Tuning sind eigene Bildschirme auf den Originalpaketen: die Listen, Vorschaubilder, Markenlogos, Wertebalken und Preise baut das Spiel im Code (GarageMainScreen 0x4af620, GaragePerfTuner 0x50a5d0), das ist nicht nachgebaut; die optischen Teile der Garage (Karosserie, Felgen, Lack, Vinyls, Abziehbilder) fehlen.

**Ton**
- Nicht angehört. Motor ist eine Schleife mit Tonhöhe statt der vier Stimmketten.

**Prüfwerkzeuge**
- `nfsu_validate` zeichnet Rennautos über `assemble_car`/`CarModel` (car.efx) und Strecken mit Nummer wie das Rennen (Streamingtabellen, world*.efx); Teilebibliotheken und Strecken ohne Nummer gehen den alten Weg (gfx/Model, ganze STREAM-Datei). Kennzahlen `car_render`, `world_render`, `car_position`. Die Bodenhöhe des Autos kommt weiter aus `City::height_near` (1001: 71.0 statt 63.7 im Rennen).
