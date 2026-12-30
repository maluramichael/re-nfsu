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

- C++17, CMake, Visual Studio 2022 mit Toolset v141_xp, Win32, statische Runtime, Windows SDK 7.1A. Mindestversion 5.01 (XP). Bauen: `uv run --no-project python -I tools/build.py`.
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
| `engine/assets/` | Chunk-Baum, JDLZ, TPK, Solids, Sektionen (`scenery`, `scenery_lod`), Streaming-Tabellen (`track_stream`), Rennroute, Zonen, Marker, Streckenliste und Karriere (`track_data`), Kollision (`collision`), Teile-Datenbank (`car_parts`), Marker (`solid_markers`), Texturflags und Material | `race/`, `module-collision.md`, `module-car_visual.md`, `module-world_render.md` |
| `engine/physics/` | `ground.h` (Vertrag GroundSource), `track_collision` (GroundSource, Wände, Kugelkontakte), `car_info` (CarTypeInfo 0x34600), `vehicle` (PhysicsMover 0x4774a0 mit RigidBody, Wheel, Suspension, Engine, DriveTrain), `dynamics_tables.h` | `module-collision.md`, `module-dynamics.md` |
| `engine/game/` | `route`, `race` (RaceManager), `ai_driver`, `player_input`, `race_simulation` (Integration ohne Grafik), `rubber_band`, `drift_scoring` (Drift-Wertung) | `race/`, `module-vehicle.md`, `drift/` |
| `engine/scene/` | `city` (Stadt nach den Regeln des Spiels), `world_view`, `world_effects` (Spiegelung, Scheinwerfer, Flares ohne D3D), `car_model` (car.efx, CarScene, CarPose), `chase_camera` mit `camera_*` (CubicCameraMover, Stoß, Sprungkamera), `free_camera` | `module-world_render.md`, `module-car_render.md`, `module-camera.md` |
| `engine/gfx/` | `device`, `texture_cache`, `shader`, `model` (Welt), `world_shaders`, `car_mesh`, `car_lighting` (Kugelflächen-Licht), `car_environment` (Cubemap), `car_skin` (Lackhaut) | `module-car_render.md`, `module-world_render.md` |
| `engine/fx/` | Geschwindigkeitsunschärfe, Postprocess, Partikel, Autoeffekte, Lichtschein, `race_effects` als Schnittstelle | `module-effects.md` |
| `engine/hud/` | Rennanzeige aus HUD_SingleRace.fng, Widgets, Zeitformat, Streckenkarte | `module-hud.md` |
| `engine/frontend/` | FEng-Pakete, Abspieler, Renderer, Schriften, Sprachtexte, Ablauf Hauptmenü → Quick Race → Strecke | `frontend/` |
| `engine/audio/` | EA-XA, Strom- und Soundbänke, Mischer, DirectSound-Ausgabe | `module-audio.md` |
| `engine/media/` | Filme: EA-Behälter, MAD-Decoder, Takt, Dateinamen (ohne Windows und D3D) | `module-movies.md` |
| `engine/validation/` | D3D-freie Teile von `nfsu_validate` (Bestand, Dateiprüfung, Szenarien, PNG, Bericht) | `module-validation.md` |
| `engine/platform/` | `window` (Win32-Fenster, Tasten) | |
| `engine/config/` | `settings` (`nfsu.ini`), `game_folder` (Spielordner prüfen und finden), geteilt von Spiel, Launcher, Setup und Test | `installer.md` |
| `launcher/` | `re-nfsu-launcher.exe`: theme and controls of this game on the launcher of anvil | `launcher.md` |
| `setup/` | `re-nfsu-setup.exe`: Installation pro Benutzer, Engine und Launcher als Ressourcen | `installer.md` |
| `winui/` | window code of the setup (dialog, test switches, folder picker, manifest) | `installer.md` |
| `app/` | `nfsu.exe`: `main.cpp` (Hauptschleife, `-shot`), `mode.h` (Schnittstelle), `menu_mode`, `race_mode`, `viewer_modes` (track, car), `game_audio`, `options`, `wall_overlay` | dieses Dokument |
| `validate/` | `nfsu_validate.exe`: Offscreen-Rendering aller Autos und Strecken, Szenarien, Bericht | `module-validation.md` |
| `shaders/` | HLSL-Nachbauten der Original-Effekte (car, world*, filter, particle, flat), beim Bauen mit fxc zu vs/ps_2_0 | |
| `tests/` | `nfsu_test.exe`: alle Leser und Module gegen die echten Dateien | |
| `tools/` | `build.py`, `validate.py`, `shots.py` (Galerie) | |

## nfsu.exe

```
nfsu.exe [-data <spielverzeichnis>] [-mode menu|race|track|car] [-track 1001] [-car RX7] [-car2 SKYLINE]
         [-paint GLOSS_L1_COLOR03] [-rim BBS_STYLE01_17_23] [-laps 2] [-tune 0..3] [-opponents 3] [-reverse]
         [-autodrive] [-overcar p[,g]] [-speed 0.1..20] [-turbo] [-debug] [-career <datei>] [-mute] [-background] [-walls] [-cam x,y,z,kurs,neigung] [-keys accept,accept,accept]
         [-quit <s>] [-shot <datei.bmp> [-shot-at <s>]] [-fixed-dt <s>]
         [-window windowed|borderless|exclusive] [-res 1280x960] [-integer 0|1] [-borders blur|black]
         [-renderer auto|d3d9|opengl] [-look original|enhanced] [-reflections screen|original]
         [-gamma original|console]
         [-start-scene on|off]
         [-skipintro | -intro] [-movie <name>] [-language auto|English|German|...]
         [-music-folder <folder with MP3s>]
         [-autopilot | -showcase [-showcase-window x,y,b,h] [-showcase-speed 0.5..20] [-showcase-sound] [-showcase-hold] [-showcase-nomusic] | -showcase-record <video.mp4>]
         [-net-host <players> | -net-join <ip[:port]>] [-net-port <n>] [-net-name <name>] [-net-line <ms>,<percent lost>] [-lobby <host[:port]>|none]
```

`-net-host 2` waits for one more player and then starts the race of `-track`, `-event`, `-laps`, `-reverse` and `-difficulty`; `-net-join <address>` takes part in it with the car of `-car`, `-paint`, `-rim` and `-tune` ([module-net.md](module-net.md#the-race)). While waiting, only the title of the window says what is going on. `-net-line 100,2` makes the own line worse on purpose: 100 ms for one way, 2 % of the packets lost. `-lobby` names the lobby server for PLAY ONLINE, `none` asks no server; it wins over `lobby` in `nfsu.ini`.

`-music-folder <folder>` plays the MP3s of that folder in random order instead of the songs of the game, in the menu and in races ([module-audio.md](module-audio/music.md#music-folder)). In `nfsu.ini` it is `music_folder`, and `own_songs` keeps where each of them plays. `-showcase-nomusic` stays without music.

`-start-scene on|off` goes before `start_scene` in `nfsu.ini`: the camera ride before the countdown ([module-crowd.md](module-crowd.md#camera-and-cars)). `on` also plays it in hidden runs and with `-autodrive`.

`-car2 <car>` starts a split screen race for two players ([race/split-screen.md](race/split-screen.md)).

`-tune` setzt alle elf Leistungspfade (Gewicht, Fahrwerk, Motor, Turbo, Nitro, ECU, Getriebe, Reifen, Bremsen, Spoiler, Bodeneffekt) auf eine Stufe, wie BuildCarPhysicsInfo 0x575960 sie aus den Tabellen des CarTypeInfo-Satzes baut; die Gegner werden an die Wertung des Spielerautos angeglichen ([race/karriere.md](race/karriere.md#opponent-rating-aggression-safety-race-skills-nfs-6419)). Im Menü wählt man nach der Strecke das Auto (MU_QuickRaceCarSelect.fng über GarageMain.fng, Auto in 3D mit Frontend-Licht) und mit C die Stufen der neun Leistungspfade (MU_PerformanceStats.fng); Auto und Stufen gehen ins Rennen.

`-fixed-dt` setzt eine feste Schrittweite: Die Zeit zählt Bilder mal Schritt statt Uhrzeit, so liefern Läufe mit `-shot` Bild für Bild dasselbe (Pixelvergleich nach Shader-Änderungen).

| Modus | Inhalt | Tasten |
|---|---|---|
| `menu` (Standard) | Hauptmenü aus `FrontB.lzc`, QUICK RACE → Modus → Auto → Strecke → Rennoptionen, Enter startet das Rennen ([frontend/quick-race.md](frontend/quick-race.md)). Runden, Können und Aufholhilfe kommen aus den Rennoptionen statt aus `-laps` und `-difficulty`, `-opponents` und `-traffic` gelten weiter. Nach dem Ziel (6 s) oder mit der Rücktaste geht es zurück ins Menü. GO UNDERGROUND führt in die Karriere (siehe `docs/race/karriere.md`). Scheitert das Menü beim Laden, gibt es eine Fehlermeldung (mit `-debug` startet `race`) | Pfeile, Enter, Rücktaste |
| `race` | Strecke mit Stadt, Himmel, Straßenspiegelung und Scheinwerfern, Autos mit car.efx und Fahrphysik nach PhysicsMover, Verfolgerkamera nach CubicCameraMover, Unschärfe, Qualm, Lichtschein, Rennanzeige (HUD), bis zu 3 KI-Gegner, Countdown, Runden, Platz, Falschfahrt, Zurücksetzen, Motor- und Musikton. Der Stand aller Autos und die Bildzeit alle 5 s in `nfsu.log` | Pfeile fahren, Umschalt Handbremse, A/Z schalten, C Kamera, B oder Strg Rückblick, R zurücksetzen (Tabelle 0x702c98) |
| `track` | Stadt einer Strecke mit freier Kamera, Spielerauto steht am Start. `-walls` zeichnet die Kollisionswände, `-cam` setzt die Kamera | W/A/S/D, Q/E, Pfeile, Umschalt |
| `car` | ein Auto zum Ansehen, Kamera kreist | Pfeile |
| `movie` | Filme aus `Movies/` (Vorspann, Story, `-movie <name>`), danach der Folgemodus (`module-movies.md`) | Esc, Enter, Mausklick überspringen |

`-autodrive` lässt die KI das Spielerauto fahren, `-keys` drückt Menütasten im Abstand von 0,8 s (im Rennen hält `pause` an, die weiteren Tasten gehen ins Pausemenü). `mouse:X:Y` bewegt dabei den Mauszeiger, `click:X:Y` klickt, `drag:X:Y` zieht mit gedrückter Taste, `wheel` dreht das Mausrad, in Punkten des Menüschirms (640x480, Ursprung in der Mitte, [frontend/mouse.md](frontend/mouse.md)). `wait` drückt nichts und wartet eine Taste lang. Beides dient Läufen ohne Tastatur.

`-autopilot` spielt vom Programmstart an mit denselben Eingaben wie ein Spieler (`docs/durchspielen.md`). `-showcase` ist derselbe Lauf in einem sichtbaren Fenster ohne Fokus. `-overcar <leistung>[,<griff>]` (1 bis 3) macht nur das Spielerauto stärker. With `-autodrive` such a car drives on the original's racing line instead of keeping the limits of a stock car ([over-car](module-dynamics/opponents.md#over-car-with--autodrive)). `-speed` lässt die Spielzeit schneller laufen (8 heißt achtfach, die Physik rechnet weiter in festen Schritten).

Im Rennen öffnet Escape das Pausemenü (MU_Pause_PC.fng: Resume Race, Restart, Options, Leave Race; Options wie in `frontend/optionen-und-pause.md`), nach dem Ziel kommt das Ergebnis (PostRaceResults.fng, Enter geht ins Menü). Im Menü geht Escape eine Ebene zurück (`frontend/pakete-und-formate.md`), in den anderen Modi schließt es das Fenster. Läufe mit `-shot` oder `-quit` zeigen bei Fehlern kein Meldungsfenster, der Fehler steht in `nfsu.log`.

### Anzeige

Gleiches Verhalten wie in den anderen Nachbauten (re-playbook HANDBUCH.md Abschnitte 4 bis 8, 10 und 18; Namen wie in re-sacredgold).

- **Fenstermodi:** Fenster mit Rahmen, randlos über den ganzen Monitor (`WS_POPUP`, Vorgabe für Vollbild) oder exklusives Vollbild von Direct3D 9 (nächster Modus in X8R8G8B8 in Monitorgröße, lehnt der Treiber ab: randlos). Alt+Enter schaltet zwischen Fenster und Vollbild um; die Eingabetaste kommt dabei im Spiel nicht an. Vor jedem Umschalten gibt der Modus seine D3DPOOL_DEFAULT-Ziele frei. `app/display.*`, `Window::set_windowed/set_borderless/set_popup`, `Device::set_windowed/set_exclusive`.
- **Oberfläche:** Menü, HUD und Streckenkarte rechnen auf dem virtuellen 640x480-Schirm des Originals. Er liegt mit einem Faktor für beide Achsen mittig im Bildpuffer (`ui_rect` in `engine/gfx/viewport.cpp`, Test `viewport_ui_rect`). Ganzzahlig (Vorgabe): auf den nächsten ganzen Faktor runden, solange höchstens etwa 10 % über den Rand ragen, sonst abrunden; würde das Abrunden um mehr als ein Viertel verkleinern, bleibt der Faktor gebrochen (25-%-Grenze). 1920x1080 ergibt 2 (1280x960), 1600x900 ergibt 2 (ragt 30 Zeilen oben und unten über), 1024x768 bleibt bei 1,6. Die 3D-Welt im Rennen zeichnet immer in voller Auflösung.
- **Ränder:** Das Menü liegt ganz im 4:3-Rechteck, auch das Auto der Autowahl (Viewport auf den sichtbaren Teil, Sichtwinkel im Verhältnis kleiner). Außen unscharf (sichtbarer Teil über 160x120 auf 32x24 verkleinert, gestreckt, mit Grau 96 abgedunkelt) oder schwarz (`engine/gfx/border_fill.*`, eigene Festlegung wie re-sacredgold). Im Rennen gibt es keine Ränder.
- **Maus:** Im Rennen (nicht in Pause und Ergebnis) bleibt der Zeiger in der Zeichenfläche (`ClipCursor`, je Bild neu) und ist dort ausgeblendet (`WM_SETCURSOR`). Frei in Menü, Pause, Ergebnis und Ansichten (Bedienung mit der Maus: [frontend/mouse.md](frontend/mouse.md)), bei Alt-Tab, Verkleinern und Fokusverlust (`Window::set_mouse_capture`, `Mode::captures_mouse`).
- **nfsu.ini** neben der Exe: `window` (Modus beim Start), `fullscreen` (wohin Alt+Enter schaltet), `width`/`height` (Fenster), `integer`, `borders`, `vsync` (auf die Bildausgabe warten, Vorgabe 1, Änderung im Spiel sofort wirksam), `renderer` (auto, d3d9, opengl; im Spiel zeigt die Zeile "Renderer*" den konkreten gebauten Renderer; ein Fehlstart fällt auf einen anderen gebauten zurück und meldet es im Hauptmenü; nur eine gespeicherte Auswahl wird auf auto gesetzt, ein -renderer-Schalter lässt den gespeicherten Wert stehen), `skip_intro` (Intro-Filme überspringen, Vorgabe 1; Schalter `-skipintro` bzw. `-intro`), `language` (Texte, Sprache und Filme, Vorgabe `auto`; Schalter `-language`, [manual.md](manual.md#language)). Das Lesen und Schreiben liegt in `engine/config/settings.cpp`, unbekannte Schlüssel bleiben erhalten. Das Spiel schreibt die Anzeigewerte beim Umschalten und Beenden. Mit `skip_intro = 0` läuft vor dem Menü der Vorspann (`module-movies.md`). Ohne Datei: Fenster mit dem größten Vielfachen von 640x480, das auf die Arbeitsfläche passt (1080p: 1280x960). Die Kommandozeile geht vor.
- **Hintergrundmodus** (`NFSU_BACKGROUND=1`, `-background`, immer bei `-shot` und `-quit`; `engine/core/background.h`): Fenster minimiert ohne Fokus (D3D9 zeichnet in den Bildpuffer weiter, `-shot` liest ihn; Moduswechsel über `SetWindowPlacement`, nie `SW_RESTORE`), kein Vollbild, Alt+Enter wirkungslos, Maus nie eingefangen, kein Ton, keine Meldungsfenster, `nfsu.ini` weder gelesen noch geschrieben (Fenster 1024x768, Oberfläche nicht ganzzahlig, damit Testbilder gleich bleiben). `tools/build.py` setzt ihn für `nfsu_test`.
- **Automatische Tests** (`tests/test_display.cpp`, re-playbook HANDBUCH.md Abschnitt 22, unsichtbare Fenster, Eingaben per PostMessage, nie ClipCursor, nie exklusives Vollbild, synthetischer Inhalt ohne Spieldaten): `display_scale_table` (Faktortabelle mit 10-%-Regel und 25-%-Grenze), `display_window_modes` (Stil, Lage gleich rcMonitor, zurück mit alter Zeichenfläche, Moduswahl ohne Wechsel), `display_alt_enter_and_keys` (einmal umschalten, gehalten nicht, Enter keine Taste, WM_SYSCHAR verschluckt, Enter allein bleibt Taste, Fokusverlust löscht alle Tasten), `display_mouse_capture_decision` (Mausfang als reine Entscheidung `Window::capture_decision`, frei beim Ziehen), `display_borders` (Bildkante bei x=320, unscharf getönt und dunkler, schwarz 0), `render_resize` (Texturen und Ziele nach neuer Bildgröße), `display_background_foreground` (Vordergrund unverändert). Schrift: `frontend_glyph_uv` (alle 985 Zeichen: Abgriffe nur auf Glyphe und leerem Rand). Maus zurückrechnen: `menu_mouse_pixels`. Nicht zutreffend: Mausrad, Kamera mit der Maus. Nur von Hand prüfbar: exklusives Vollbild am echten Monitor, XP.

## Bildreihenfolge im Rennen

`RaceSession::draw` (`app/race_mode.cpp`) nach RenderFrame 0x40a580 und RenderFrameMain 0x409580 auf Grafikstufe 3:

1. Cubemap der Autos: sechs Seiten 128 x 128 aus der Kamera (0x40b340, 0x40ad60), nur die Welt (0x40967c..0x40975d).
2. Szenenziel wählen und löschen (0x40a890, SceneRTSelect 0x40abd0).
3. `City::draw`: Straßenspiegelung 320 x 240 mit gespiegelten Autos (Ansicht 4, 0x408410, 0x445ec0), Himmel, Welt mit Scheinwerfer des Spielerautos (Ansicht 8, 0x40a140, 0x4100a0), dann im Rückruf die Geschwindigkeitsunschärfe 0x40cd40 und die Autos, danach die Lampen-Flares ohne Tiefe (0x544f30).
4. Partikel 0x404110 und Lichtschein der Autolichter 0x56d8d0/0x5447c0.
5. Szene in den Bildpuffer (0x40a6b6), dann Wände (`-walls`) und die Rennanzeige (Hud::RenderPass 0x409cd0, TrackMap::Draw 0x58e810).

Je Bild davor: Eingabe, Simulation mit `dt * time_scale()` (Zeitlupe 0.4 der Sonderkameras, 0x42da40), Kamera, Effekte (Weltschritte 1/60 s), HUD-Zustand.

## XP-Prüfung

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
- Runde 1 und Runde 2 sind auf dem XP-Testrechner nicht gelaufen: ps_2_0 auf der GeForce 7800, D3DRS_BLENDFACTOR (Fähigkeit D3DPBLENDCAPS_BLENDFACTOR wird nicht geprüft), Bildzeit mit Cubemap, Ton.
- Reset bei Größenänderung und verlorenem Gerät ist verdrahtet, aber nicht ausgelöst worden.

**Fahren und KI**
- Wandstoß nach Contact::ResolveImpulse 0x46bae0 (Werte von CarCollisionBody), die Kontaktsuche ist eigen (Kugeln statt GJK, `module-dynamics.md`). Autos stoßen sich mit demselben Stoß (Kontaktsuche eigen); Crashkamera ab Stoß 35 angeschlossen, Stoßfunken fehlen.
- Gummiband der KI nachgebaut (0x44bd10, 0x44c010, Tabelle RacerAITuning 0x34b00, Wirkung 0x479160 auf Motormoment und Reifengrenzen; `engine/game/rubber_band.h`), Können der KI fest 4. Nitro mit Tuning-Stufe (`-tune`, Taste Leertaste oder N): Tank CarState+0x3b0..+0x3bc, Zünden 0x4654f0, Brennen bis zum Rest (0x4286a0), Zuschlag Kurve mal Stärke im Motor 0x46cff0; die KI zündet nach 0x44cac0 (vier Räder am Boden, ab Gang 2, Wartezeit je Können aus RacerAITuning). Drift-Wertung (DriftManager 0x43e310, Driftposten, Rangliste mit drei Wertungsgegnern über die Zonen Typ 6, HUD_Drift.fng, Ergebnis; ohne Belag 3 und Zusatzposten, `drift/`). Drift- und Dragphysik nach Rennart (`-event drift|drag`, aus dem Menü durchgereicht, `-difficulty 0..2`): Mischzeile 0x473fc0 in 0x57f2b0, Gierdämpfung 0x479350, Drag-Nicken 0x479290, Nitrostoß im Drag, Gegenlenktabelle je Art. 0x479c30 ist nachgebaut (`physics/assists`), die Lenkhilfskraft 0x42a860 wirkt im Original nie (`module-dynamics.md`), Motorwackeln 0x46ccc0 fehlt. Startimpuls 0x479640 und Leistungsklasse (RideInfo+0x424) sind nachgebaut (`module-dynamics.md`); die Lücke SKYLINE 0-60 mph (4,38 s) bleibt, der Impuls greift beim Allrad nicht. Dragrennen sind spielbar (Spurwechsel, Handschaltung mit Bewertung, Motorhitze, Gegner, HUD, Statistik; `module-drag.md`).
- Startzustand in `Vehicle::reset` (Leerlauf, Kupplung offen) ist vermutet; Rennen 1102 hängt daran. Die KI ist eine eigene Routen-KI, noch auf das alte Fahrmodell abgestimmt (fährt auf 1001 durch den Park).
- Im Stillstand ein Zittern von etwa 0,03 m/s (Ruhedämpfung wie im Original, Vergleich auf dem XP-Testrechner offen). Belag je Rad aus der Kollision mit Haftung, Gleiten und Rollwiderstand der Tabelle 0x6ef2f0 (`module-dynamics.md` "Beläge").

**Grafik**
- Lichtschein der Autos: Flare-Typ je Marker und Textur-Tabelle 0x72fa14 ungeklärt.
- Autos: Vinyls, Abziehbilder, Neon fehlen; Radmatrizen des Spiels (FUN_0042a120) nicht gelesen.
- Cubemap-Seiten ohne Partikel und Schein; Seitenkameras (0x40ad60) nicht gegen das Original geprüft.
- Kein echtes Streaming, Strecke 1001 vermisst 3 Texturen, 1201 60. Die Teststrecke 1099 lädt mit dem Streckenlader (39 Blöcke, Himmel, Start; 02.12.2026); nur das Laden der ganzen `STREAML1RX.BUN` über den alten Weg scheitert an TRN_GUARDRAIL_01.
- Bildzeit: Sektionswahl und Zeichenaufrufe nicht optimiert (Hüllbaum 0x34104 ungenutzt). Das Original zeichnet die sechs Cubemap-Seiten auch in jedem Bild (alle Ansichten fest aktiv, RenderViews_InitLists 0x40ac80). Echte Zahlen kommen erst vom XP-Testrechner.

**Anzeige, Eingabe, Oberfläche**
- HUD: Mischung der Karte (wirkt im Rennen als heller Kasten) und Symbolausrichtung vermutet, Rangliste fehlt.
- DirectInput 8 (`platform/joystick`, `JoystickSource`): erstes Spielgerät wie EZWheel 0x418e10/0x419220, Belegung eigen (X lenkt, Y Gas/Bremse, Knöpfe 0..6, Steuerkreuz), Vibration und Kraftrückmeldung siehe [module-input.md](module-input.md), ohne Menüsteuerung; mangels Gerät auf dem Entwicklungsrechner nur die Zuordnung getestet (`input_joystick_mapping`). Exe importiert dafür DINPUT8.dll (auf XP vorhanden).
- Frontend: Beschreibungszeile leer. Autowahl und Tuning sind eigene Bildschirme auf den Originalpaketen: die Listen, Vorschaubilder, Markenlogos, Wertebalken und Preise baut das Spiel im Code (GarageMainScreen 0x4af620, GaragePerfTuner 0x50a5d0), das ist nicht nachgebaut; die optischen Teile der Garage (Karosserie, Felgen, Lack, Vinyls, Abziehbilder) fehlen.

**Ton**
- Nicht angehört. Motor ist eine Schleife mit Tonhöhe statt der vier Stimmketten.

**Prüfwerkzeuge**
- `nfsu_validate` zeichnet Rennautos über `assemble_car`/`CarModel` (car.efx) und Strecken mit Nummer wie das Rennen (Streamingtabellen, world*.efx); Teilebibliotheken und Strecken ohne Nummer gehen den alten Weg (gfx/Model, ganze STREAM-Datei). Kennzahlen `car_render`, `world_render`, `car_position`. Die Bodenhöhe des Autos kommt weiter aus `City::height_near` (1001: 71.0 statt 63.7 im Rennen).
