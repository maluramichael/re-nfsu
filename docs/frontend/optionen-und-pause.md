# Frontend: Optionen, Hauptmenü, Pausemenü, Ergebnis

## Optionen und Hauptmenü (07.12.2026, Karte 3517)

Gelesen an der Disassembly des eigenen Abbilds und an den Paketen; Funktionsnamen aus dem Caliko06-Klon (Commit `78f6fc3`, `census/names.tsv`, `docs/re/gameflow.md` Abschnitte 6 und 7).

### Hauptmenü

`Screen_MU_Main_PC::NotificationMessage` 0x4b3240: OPTIONS geht nach `MU_OptionsSelector_PC.fng`, STATISTICS nach `MU_UG_StatsScreen.fng`, CUSTOMIZE RIDE nach `MU_MainMenuCarCustomize.fng`, PLAY ONLINE nach `MU_Online_NetworkLogin.fng`. Die Beschreibung unter dem Menü setzt der Code je Knopf (0x4b31b0), das ist jetzt umgesetzt.

| Knopf | Hier |
|---|---|
| OPTIONS | Optionen (unten) |
| PLAY ONLINE | host, list of games, join by address ([module-net.md](../module-net.md#the-menu)) |
| STATISTICS | `MU_UG_StatsScreen.fng` (`frontend/karriere-bildschirme.md`, Statistik) |
| CUSTOMIZE RIDE | Garage (`module-garage.md`); ohne Karrieredaten dieselbe Meldung |

### Rubrikenwahl und Liste

Dateien: `engine/frontend/options_screens.*`, `menu_key.h`. Neun Knöpfe (0x4d4610) mit Beschreibung (0x4d44d0). SAVE/LOAD: [spielerprofile.md](spielerprofile.md#save-games-nfs-6426), TRAILERS: siehe unten. CREDITS zeigt den Abspann, EA GAMES TRAX die Liedliste (`trax_screen.*`, `docs/module-audio.md`). Die Liste ist `MU_Options_PC.fng`: `Setup` 0x4d0b70 blendet alle zehn Zeilen aus, jede Rubrik zeigt ihre. Die Knöpfe `OptionName_N` reichen Highlight und Unhighlight mit Antwortart 1 an Balken und Beschriftung weiter.

| Rubrik | Zeilen (Fundstelle) | Wirkung |
|---|---|---|
| AUDIO (0x4d1f30) | Volume, Speech and Movie, Music, Sound Effects, Car, Tire Volume; Regler 0 bis 1 in Schritten von 0,1 auf zehn Balken, im Abbild alle 0,9 | wirksam = Gesamt mal Regler (0x5a4d13), sofort; je Regler eine Gruppe des Mischers (`docs/module-audio.md`) |
| CAMERA (0x4d2700) | Favorite Drive Camera: Far, Close, Bumper Cam (Plätze 0x758928); Jump Cameras: Regler 0 bis 255, Schritt 64 | Startansicht und Stufe der Sprungkamera |
| CAR (0x4d2820) | Transmission: Auto, Manual; Stability Control | Schaltung; Stability Control: `../module-dynamics.md` |
| CONTROLLER (0x4d2f60) | Controller Setup; Vibration; Player 2 Controller Setup (own addition) | Tastenbelegung. Vibration an/aus ([module-input.md](../module-input.md)) |
| DISPLAY (0x4d32e0) | Track Map Modes: 3-D (1), 2-D (3), Off (6), rechts herum 3-D, Off, 2-D (0x4d0760); Speedometer Units; Setup Player HUD; Configure Graphics Card; Leader Board | Karte, Tacho und Rangliste. Setup Player HUD: see [below](#setup-player-hud) |

"Configure Graphics Card" opens the original `PC_graphics.fng` (Screen_PC_Graphics 0x414c40): Resolution (the five sizes of `PC_graphics.fng` and 1600x900, 1600x1200, 1920x1080), Details (the three blocks low, medium, high from `gGraphicsQualityLevel` 0x736334 and `GraphicsQuality_Set` 0x410ed0), Customize Display Settings and Default Settings. Customize Display Settings opens `PC_customize_graphics.fng` (Screen_PC_Customize_Graphics 0x4155b0) with the original rows and segmented bars: Car Reflection Update Rate, Car Reflection Detail, Car Shadow, Car Headlight, Car Geometry Detail, Crowds, World Detail, Road Reflection Detail, Light Trails, Light Glow, Animated Texture, Particle System and Motion Blur. Fog is hidden (the PC game has no fog). The switches live in `GraphicsSettings` (`engine/config/graphics_options.h`) and are stored as `gfx_*` in `nfsu.ini`; their wiring is in `app/graphics_wiring.h`. The engine adds a "Window Settings" row in DISPLAY for Window Mode, Integer Scaling, Borders, VSync and Renderer*; window mode and size take effect when the screen is left; integer scaling, borders and VSync at once. Car Geometry Detail and Car Shadow apply live too (the menu car reloads, race cars rebuild in the pause screen); Car Geometry Detail off starts at LOD B. The renderer row shows the concrete renderer this build uses (Automatic resolves to it) and only offers backends compiled into the build; with just one built backend it is greyed out with that value visible. Changing it asks with a two-button question in the style of QUIT TO WINDOWS (`GenericDialog.fng`, Cancel chosen) and is saved in `nfsu.ini`; it takes effect at the next start. If the selected renderer cannot start, the game falls back to another built renderer and shows a notice in the main menu; it resets `renderer` to `auto` only when the failed renderer was the saved selection, not one given with `-renderer`. Car Reflection Update Rate uses the original face cycle (0: off, 1: one face per frame, 2: three faces from the 4-row table 0x702ac0, 3: all six); Car Shadow 0..2 switches the shadow off, uses the blob shadow or adds the `SHADOWRAMP` outline. "Default Settings" resets the preset to level 3 after a `GenericDialog.fng` question (Cancel chosen).

The 13 rows in `PC_customize_graphics.fng` (Speed.exe 1.4, option fields set by `ApplyOptionsToGlobals` 0x416a40) map to these engine effects. Defaults are the full-detail values set by `GraphicsQuality_Set` 0x410ed0.

| Row | Original values, default | Engine effect |
|---|---|---|
| Car Reflection Update Rate, 0x700e74 | 0..3, default 3 | Reflection cubemap updates: off, one face per frame, three faces, or all six faces |
| Car Reflection Detail, 0x700e78 | 0/1, default 1 | Draw world sections into the car reflection cubemap |
| Car Shadow, 0x700e7c | 0..2, default 2 | Off, blob shadow, or blob plus `SHADOWRAMP` outline |
| Car Headlight, 0x700e80 | 0/1, default 1 | Project the player's headlight pass onto the road and cars |
| Crowds, 0x700e8c | 0/1, default 1 | Draw or skip bone animated crowd groups |
| Road Reflection Detail, 0x700e90 | 0..2, default 2 | Off, world only, or world and cars in the road reflection |
| Motion Blur, 0x700e98 | 0/1, default 1 | Apply the speed blur post-process |
| Light Trails, 0x700e9c | 0/1, default 1 | Draw the light streak pass |
| Light Glow, 0x700ea0 | 0/1, default 1 | Draw lamp flares |
| Animated Texture, 0x700ea4 | 0/1, default 1 | Update animated textures and material UV offsets |
| Particle System, 0x700ea8 | 0/1, default 1 | Update and draw particles |
| World Detail, 0x700eb0 | 1..3, default 3 | Select world LOD; level 1 also uses the low-detail quality mode |
| Car Geometry Detail, 0x700eb4 | 0/1, default 1 | Start car LOD selection at B or A |

The engine applies these through shared `render::Device` code, so Direct3D 9 and OpenGL use the same switches. The launcher exposes the 13 keys on its Picture page. The implementation and per-setting wiring tests are in `engine/config/graphics_options.*`, `app/graphics_wiring.h` and `tests/test_graphics_options.cpp`; `tests/test_launcher.cpp` checks that all 13 controls belong to Picture.

### Setup Player HUD

`MU_OptionsHUD.fng`, "HUD SETUP" (`engine/frontend/hud_setup_screen.*`; Speed.exe 1.4: row 0x4d0620, handler 0x4d0850, factory 0x4d6210, set-up 0x4d6270, messages 0x4d67b0, mouse 0x4d6690). It chooses which gauges the race shows. **The original has no screen that moves a gauge**: the places are fixed in the HUD packages.

| Row | Setting (player 1) | Player bit | Key |
|---|---|---|---|
| Gauges | 0x7588c6 (0x4d6a30) | 0x40 | `hud_gauges` |
| Position | 0x7588c8 (0x4d6a70) | 0x10 | `hud_position` |
| Lap Info | 0x7588ca (0x4d6ab0) | 0x100 | `hud_lap_info` |
| Split Time: Race Leader, Lap Record, Best Lap, Last Lap, Off | 0x7588d4, 0 to 4 (0x4d6af0) | 0x4, clear when Off | `hud_split_time` = `leader`, `record`, `best`, `last`, `off` |
| Score | 0x7588cc (0x4d6b40) | 0x400 | `hud_score` |

- 0x4b47a0 copies the settings into the player when a race starts. The leader board (0x7588c5, bit 0x200) has its own row in DISPLAY.
- First values (0x4a9dd0): everything on, split time against the race leader.
- Left goes forward through the split times here and Right goes back (0x4d6af0). In the pause menu it is the other way round (0x4bff40). Both ends wrap.
- The original keeps a second set of values for the second player on one screen (0x7588c7 and so on), which this engine does not have.
- The values belong to the player profile. Test: `tests/test_hud_setup.cpp`.

### Tastenbelegung

`PC_keyboard_config.fng` und `PC_joypad_config.fng`: zwölf Aktionen, Tastatur mit erster und zweiter Taste (Primary, Secondary), Joypad mit einem Eingang. Hoch über die erste Zeile führt zu den Reitern, links und rechts wechselt dort Tastatur und Joypad. Enter wartet auf eine Taste bzw. einen Knopf, das Steuerkreuz oder eine bewegte Achse; Escape oder Rücktaste brechen ab; C stellt die Vorgaben des Reiters her. Eine Taste gehört immer nur einer Aktion. Der Reiter "Wheel" ist ohne Funktion, Lenkräder nutzen die Joypad-Belegung.

"Player 2 Controller Setup" (own addition, third row of CONTROLLER, also in the pause menu) opens the same page with the bindings of player 2 in split screen ([split-screen.md](../race/split-screen.md#controls)).

### Speichern

Mit geladenem Profil stehen die Werte in dessen Datei ([spielerprofile.md](spielerprofile.md#settings-per-profile-nfs-6426)), sonst und für die Anzeige gilt: Alles liegt in `nfsu.ini` (`engine/config/settings.cpp`, Liste in `game_options.cpp`) und wird nach jeder Änderung geschrieben, nicht in Hintergrundläufen (die Anzeige beim Verlassen der Grafik). `-keys` kennt zusätzlich `key:<Name>` für die wartende Tastenbelegung.

### Annahmen und Abweichungen

- Tastennamen sind eigene englische Namen; woher das Spiel seine nimmt, ist nicht gelesen.
- Tastaturbedienung der Belegung (Reiterzeile, Z oder C für Vorgaben, eine Taste nur einmal) ist eigene: das Original wird dort mit der Maus bedient (`InitKeyboardConfig` 0x413a70 nicht vollständig gelesen). Mit der Maus: [mouse.md](mouse.md).
- Die Sprungkamera rastet auf 0, 64, 128, 192, 255; der Regler des Spiels rechnet gleitend mit Schritt 64 und Anschlag.
- Vorgabe der Tachoeinheit ist KM/H wie bisher.
- Vorgabe der Verfolgerkamera ist Far wie bisher in der Engine. Im Speicherabbild steht der zweite Platz (Close, `[0x758938]` = 1); eine Stelle, die die Vorgabe setzt, ist nicht gefunden, das Abbild kann also eine Wahl des Spielers zeigen. Auch die übrigen Vorgaben (Lautstärken 0,9, Sprungkamera 128, Karte 3-D) stammen aus dem Abbild, nicht aus einem Initialisierer.

### Prüfung

`nfsu_test options_` (Schreibweise der ini, Wirkung auf die Eingabe, alle Bildschirme und Meldungen auf den Originalpaketen). Bilder im Bilderordner `3517/`, aufgenommen mit `-keys` und `-shot`.

### Trailers (NFS-6426)

Speed.exe 1.4, 0x4d3f30: the list has one row, "NASCAR Thunder 2004" in the American version and "SSX 3" in the others. The handler 0x4d6160 plays `MOVIES\NASCAR.mad` or `MOVIES\intSSX.mad` (names built at 0x4d60d9) on `TrailerMovie.fng` and returns to the list when the movie ends or is skipped.

The engine shows a row for each of the two files that is in the `Movies` folder of the copy and plays it like the other movies ([module-movies.md](../module-movies.md)). With neither file TRAILERS reports "disabled"; this is our own rule. Test: `trailers_screen`.

## Pausemenü und Ergebnis (07.12.2026, Karte 3535)

Gelesen an der Disassembly des eigenen Abbilds und an den Paketen aus `INGAMEB.BUN`; Funktionsgrenzen aus dem Dekompilat im Caliko06-Klon (Commit `78f6fc3`, `census/ghidra/decomp_0x4a6800_0x54c000.c`, ab 0x4bd900) und `docs/re/gameflow.md` Abschnitt 6.

### Liste und Rubriken

`frontend/pause_menu` führt `MU_Pause_PC.fng` (Resume Race, Restart, Options, Leave Race). Options öffnet `MU_PauseOptionsSelector.fng` und je Rubrik `MU_PauseOptions_PC.fng`; die Logik ist `options_screens` mit `set_race`, also dieselbe wie im Hauptmenü. Die Überschrift ist der Sprachtext `MU_PAUSE_<RUBRIK>` (0x4c0aa0). Rubriken nach dem Handler 0x4c28c0:

| Rubrik | Zeilen (Fundstelle) | Hier |
|---|---|---|
| Audio (0x4c1b50) | Volume, Music, Speech and Movie auf den Schiebereglern 4, 5, 3 | sofort an den Mischer; Effekte, Auto und Reifen stehen nur im Hauptmenü |
| Camera (0x4c1ca0) | Favorite Drive Camera, Jump Cameras | die Kamera wechselt schon hinter dem Menü |
| Car (0x4c1dc0) | Transmission (im Drag "Shift Assist"), Stability Control, in a drag race also Damage | all at once, `../module-dynamics.md`; see the notes on both below |
| Controller (0x4c1e80) | Vibration | `vibration` ([module-input.md](../module-input.md)). Dazu "Controller Setup" (Ergänzung, siehe unten) |
| Display (0x4c1ed0) | Gauges, Customize, Rearview Mirror, Track Map Modes | Tacho und Karte sofort. Customize: see below. Rearview Mirror: only with the bumper camera, at once (`../module-camera.md`) |
| HUD (0x4c2000) | up to five, by the kind of race: [below](#rows-of-hud-by-race-nfs-7646) | all at once |

Die Schalter der Anzeige sind Bits in `Player+0x30`, gelesen an den Zeilen-Handlern: Gauges 0x40 (0x4bf4a0), Position 0x10 (0x4bfcb0), Lap Info 0x100 (0x4bfd90), Leader Board 0x200 (0x4bfe70), Split Time 0x4 mit Auswahl der Vergleichszeit (0x4bff40), Score 0x400 (0x4c00a0). Am Tacho-Bit hängen nach der Maske 0x42e620 auch Nitro, Driftanzeige und Motorhitze: "Gauges: Off" blendet im Drift und im Drag auch diese aus.

Rubrik 6 (EA Trax) hat in der Rubrikenwahl keinen Knopf, "Debug" (7) ist ausgeblendet. Was es nicht gibt, meldet `GenericOKDialog.fng` (aus `GLOBALB.BUN`) mit demselben Text wie im Hauptmenü.

Neue Schlüssel in `nfsu.ini` (und damit Felder im Launcher): `hud_gauges`, `hud_position`, `hud_leader_board`, `hud_lap_info`, `hud_score`, je `on` oder `off`, und `hud_split_time`. Die Zeile "Leader Board" unter OPTIONS, DISPLAY im Hauptmenü stellt jetzt denselben Wert. Gespeichert wird nach jeder Änderung wie im Hauptmenü, nicht in Hintergrundläufen.

### Bedienung

Pfeile wählen, links und rechts ändern, Enter bestätigt, Rücktaste geht eine Ebene zurück. Escape und die belegte Pausetaste gehen auch eine Ebene zurück und setzen auf der Liste das Rennen fort. Auf der Liste selbst tut die Rücktaste nichts, weil sie im laufenden Rennen das Rennen verlässt. `-keys` wirkt jetzt auch im Rennen: `pause` hält an, die übrigen Menütasten gehen ins Pausemenü.

### Rows of HUD by race (NFS-7646)

Speed.exe 1.4, 0x4c2000 asks in this order and takes the first that fits. The rows always stand in the order of the table.

| Race | Asked in 0x4c2000 | Rows from | Split Time | Position | Leader Board | Lap Info | Score |
|---|---|---|---|---|---|---|---|
| Drag | `[0x78a334]` or `[0x7361a0]` | 0x4c2190 | yes | yes | | | one player |
| Drift | `[0x78a335]` or `[0x73619c]` | 0x4c20e0 | yes | yes | yes | yes | yes |
| Free run on a circuit | race condition `[0x78a2fc]` 1, lap target `[0x78a30c]` 0, not online (`[0x78a358]` 0) | 0x4c2230 | yes | | | yes | |
| Free run on a sprint track | the same; 0x4c2230 asks for bit 4 of TrackInfo +0x74 itself | 0x4c2230 | yes | | | | |
| Sprint | bit 4 of TrackInfo +0x74 | 0x4c2390 | yes | yes | yes | | one player |
| Race with a time limit on a circuit | `[0x78a300]` neither 0 nor 0x7fffffff | 0x4c2440 | yes | yes | | | yes |
| Circuit, Lap Knock Out | everything else | 0x4c22c0 | yes | yes | yes | yes | one player |

- **Time trial:** all seven of the career run on sprint tracks, so they show the rows of a sprint. The row with the time limit is for circuits.
- **Online:** 0x4b6501 sets the time limit in every online race, so a circuit there has the rows of a race with a time limit.
- "One player": `[0x78a310]` = 1, with two players on one screen the row is missing.
- Bit 4 of TrackInfo +0x74 is set for the tracks 1102 to 1109, the same that are open roads (+0x69); the drag tracks are open too, but drag is asked first.
- A row that is not shown keeps its value. HUD SETUP in the main menu always has all rows.
- Code: `PausedRace` and `hud_rows` in `engine/frontend/options_screens.*`, `paused_race` in `pause_menu.*`. Tests: `pause_hud_rows`, `pause_race_kinds`.

### Question before Restart and Leave Race (NFS-7645)

Speed.exe 1.4: only these two rows ask, Resume Race (0x4cdc40) and Options (0x4cdca0) do not. Restart (0x4cdcf0) and Leave Race (0x4cddb0) open `MU_PauseConfirm.fng` (from `INGAMEB.BUN`) with the same window class as `GenericDialog.fng` (0x4dc6e0, 0x4dc7c0): a text, OK and Cancel, Cancel chosen at first. OK sends the action back to the list (0x4cd7b0), Cancel and Escape (0x4dc840) only close the window.

| Row | When | Text |
|---|---|---|
| Restart | one player | "Restart Race? Restarting causes you to lose any style points earned during this race. Continue?" (0xe1a57d51) |
| Leave Race | tournament of the career that is not won yet (0x5a2f10) | "Quit Tournament? Quitting a tournament causes you to lose your tournament progress. Continue?" (0x0a1048ab) |
| Leave Race | several tracks of the quick race (`[0x777cb8]` = 4) | "Quit Tournament" (0x5fca71b2) |
| Leave Race | free run | "Quit Race?" (0x7e9ccc8f) |
| Leave Race | every other race | "Quitting out of a race counts as a loss in your stats. Would you like to continue?" (0x7d11e4d1) |

Not built: with two players on one screen Restart asks only "Restart Race?" (0xb6583410), and online Leave Race asks "Quit Race?" unless a flag of the connection is set (0x438a60, presumably a ranked game). Both show the common texts here.

### Ergebnis

`frontend/race_results` baut die Zeilen aus der Simulation (Zeit, Abstand, beste Runde, Driftpunkte) und führt die Seiten Ergebnis, Drag-Statistik, Gesamtwertung und `PostRaceMenu`. `app/post_race` trägt nur die Etappe ein und macht aus dem Ausgang den Moduswechsel.

### Annahmen und Abweichungen

- **Tastenbelegung im Rennen:** Für die Rubrik Controller zeigt das gelesene Original nur "Vibration". "Controller Setup" mit `PC_keyboard_config.fng` und `PC_joypad_config.fng` (aus `FrontB.lzc`) ist eine Ergänzung. Dass der Ausgang der Belegung (0x4159a0) nach `MU_PauseOptions_PC.fng` sucht, spricht dafür, dass auch das Original sie von dort erreicht; auf welchem Weg, ist nicht gelesen.
- **Customize in the pause menu:** the original (row 0x4bf270, handler 0x4bf770) opens `PC_customize_graphics.fng`, "Customize Display Settings", with details of the graphics card (car and world detail, reflections, shadows, light trails). It has nothing to do with the gauges. Here the row opens that same package; "Window Settings" beside it opens the engine display options (Window Mode, Integer Scaling, Borders, VSync, Renderer*).
- **Rangliste:** Nach 0x42e620 braucht sie die Option 0x78a3f9 und das Bit 0x200 des Spielers. Die HUD-Zeile der Pause schaltet das Spielerbit (0x4bfe70); ob die Zeile unter OPTIONS, DISPLAY im Hauptmenü die andere Option stellt, ist nicht gelesen (Annahme). Hier stellen beide Zeilen denselben Wert `hud_leader_board`.
- **Stability Control in the pause menu:** the row handler 0x4beec0 always writes 1 (Off) to the car, whatever the row shows. That looks like a bug of the original; here the car gets the value shown.
- **Shift Assist:** the PC version 1.4 has the row and its code, but cannot reach them: in a drag race 0x4c1dc0 only shows the row "Damage" (0x78a336, `../module-drag.md` 5a). No key of the original works the clutch either. Here the row is shown, and the clutch has a key of its own, X (`bind_clutch`).
- Closing the window (X, Alt+F4, Cmd+Q) asks `QUIT TO WINDOWS ?` in the menu, the pause and the results. A name or key being entered is dropped. While the question or another window is open the program closes without asking: a second request always ends it. In background and spectator mode it closes at once.
- Hinter der Tastenbelegung wird die Rennanzeige nicht gezeichnet (eigene Wahl: die Pakete dunkeln nichts ab).

### Prüfung

`nfsu_test pause_` und `nfsu_test results_`: Menütasten, Wirkung der Änderungen, Ausblenden in der Anzeige, alle Rubriken auf den Originalpaketen, Ergebniszeilen eines gefahrenen Dragrennens und die Seitenfolge im Turnier, alles ohne D3D. Aussehen und Verdrahtung in `app/race_mode` brauchen Grafik: Bilder aller Bildschirme im Bilderordner `3535/`, aufgenommen mit `-mode race -keys pause,... -shot` im Hintergrundmodus (Kamerawechsel und "Gauges: Off" wirken im laufenden Spiel).
