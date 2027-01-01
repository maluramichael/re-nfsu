# Internes Menü (Karte 3798)

Nach Playbook Abschnitt 37: ein Menü im laufenden Spiel, in dem man Einstellungen direkt ändert. Das Gerüst (`re::menu::Menu`, `include/re/menu.h`, Zeilen als Daten, Navigation, Tastenfang, Zeichnen über Rückrufe) kommt aus anvil; nfsu liefert die Zeilen, die Ini-Anbindung und das Zeichnen.

## Bedienung

- **F10** öffnet und schließt es (Escape oder Rücktaste schließen ebenfalls und wirken bis zum Loslassen nicht auf den Bildschirm darunter). Die Taste ist einstellbar: im Menü selbst (Reiter Controls, Zeile "Internal menu (in game)", Enter, dann die neue Taste; Escape bricht ab) und im Launcher (Reiter Controls, Schlüssel `bind_menu` in `nfsu.ini`).
- Hoch und runter wählen die Zeile, links und rechts ändern den Wert (gehaltene Taste wiederholt), Bild hoch und Bild runter oder Tab wechseln den Reiter, Enter aktiviert Aktionen und Tastenzeilen.
- A key changes at most once per frame (`Window::pump_messages`), a second change waits for the next one. So a press shorter than a frame is not lost, in the menu and in the race.
- Solange es offen ist, steht das Spiel still, Eingaben gehen nicht an den Modus (Tastenfreigaben und getippte Zeichen werden verworfen), Escape schließt nicht das Fenster, die Maus wird freigegeben.
- It is drawn as a texture of its own over the game (text by `platform/text_bitmap.h`, like the display of the autopilot), at least 512 x 512 pixels, larger in a large window.

## Reiter

| Reiter | Zeilen | Schlüssel in `nfsu.ini` |
|---|---|---|
| Interface | Ganzzahl-Skalierung, Ränder, performance display and its corner | `integer`, `borders`, `performance_display`, `performance_corner` |
| Graphics | Fenstermodus, Ziel von Alt+Enter | `window`, `fullscreen` |
| Sound | sechs Lautstärken | `volume_*` |
| Game | Intro überspringen, Verkehr, street props, Getriebe, Stability Control, Shift Assist, Einheiten, Streckenkarte, Kamera, Sprungkamera, drag cameras, track line, damage in a drag race, dark broken lamps, vier HUD-Anzeigen | `skip_intro`, `traffic`, `street_props`, `transmission`, `stability_control`, `shift_assist`, `speed_units`, `track_map`, `drive_camera`, `jump_camera`, `drag_cameras`, `drag_track_line`, `drag_damage`, `drag_dark_lamps`, `hud_*` |
| Controls | erste Taste jeder Aktion, Menütaste | `bind_*` (Platz 1), `bind_menu` |
| Player 2 | first key of every action of player 2 in split screen | `bind2_*` (first place) |
| Saves | "Save career now" | schreibt den Spielstand des aktuellen Profils |
| Teleporter | nur mit `cheats = 1`, siehe unten | nichts |

Die Tabelle steht einmal in `engine/config/menu_entries.cpp`. Der Test `internal_menu_covers_option_fields` hält sie gleich mit `option_fields()`: Kommt ein Schlüssel des OPTIONS-Menüs dazu, schlägt er fehl, bis das interne Menü eine Zeile hat. Der Launcher erzeugt seine Felder aus derselben Liste, `bind_menu` steht dort automatisch auf dem Reiter "Controls".

## Teleporter for testers

With "Teleporter for testers" switched on in the launcher (Game page, `cheats = 1` in `nfsu.ini`) the menu has a last tab Teleporter. It opens wherever the menu opens, in the main menu and in a race.

| Row | |
|---|---|
| After the jump | As carried (the car, parts and money of the current career), As in a new game (start car, nothing bought), Everything (as carried, with every performance part) |
| Career event, Start the event | every career event of `FrontEnd/FrontB.lzc`, from its first stage, without the story movie before it |
| Track, Reverse, Start on the track | every track of the track table in `Global/GLOBALB.BUN` whose race file is there, once per single player mode it allows; laps and opponents as in a quick race |

Without a career, or before the first car is chosen, "As carried" and "Everything" use the start car of a new game. A jump runs on a copy of the career without a save file (`app/teleporter.*`, `engine/frontend/teleport.*`), so results, money, records and style points of a jumped race are gone when it ends, and no save of the player is written. It ends in the main menu, where the own career is back. A race of the own career that a jump leaves is dropped without being booked.

## Speichern

Beim Schließen gehen die Werte in die laufenden Einstellungen (Lautstärke wirkt sofort, Fenstermodus über `Display::request`) und die **geänderten** Zeilen in `nfsu.ini`; unveränderte werden nicht geschrieben, damit Schalter der Kommandozeile (`-res`, `-skipintro`) nicht dauerhaft werden. Unbekannte Schlüssel der Datei bleiben. Eine Aktion auf eine Taste, die schon die Menütaste ist, wird abgelehnt (sonst stünde man ohne Menü da); die Menütaste nimmt die Taste dagegen einer Aktion des Spiels weg.

## Performance display

Frames per second, frame time and, in a network game, latency, drawn on top of the finished frame (`app/perf_overlay.cpp`, the part all our engines share is `re/perf.h` of [anvil](https://github.com/maluramichael/anvil)). Off by default. **Ctrl+F11** goes off, small, detailed, also without the F10 menu; the choice is written to `nfsu.ini`.

- `performance_display = off | small | detailed`, `performance_corner = top_left | top_right | bottom_left | bottom_right`.
- Network game: the host shows each player, a player shows the host, there and back in ms (`NetGame::round_trip_ms`; unknown after 3 s without a state). Detailed also shows packets per second out and in, and the states that never came (gaps in their numbers).
- Hidden runs, `-shot`, `-autopilot`, `-showcase`, `-turbo` and recordings never show it. For checking it there: `NFSU_PERF_TEST=detailed` (no switch).

## Wann es nie öffnet

Im Hintergrundmodus, mit `-autopilot`, `-showcase`, `-turbo` und `-shot` (Playbook Abschnitt 18 und 30). `NFSU_MENU_TEST=1` allows it there for a test that presses the keys itself, `NFSU_MENU_TEST=cheats` also turns the teleporter on (hidden runs do not read `nfsu.ini`). Für Prüfläufe öffnet `NFSU_OPEN_MENU=1` es auch dort gleich beim Start (kein Schalter, kein Launcher-Feld): `NFSU_OPEN_MENU=1 NFSU_BACKGROUND=1 nfsu.exe -data <spiel> -shot menu.bmp -shot-at 3`.

## Bewusste Lücken

- **Cheats and developer switches** (Playbook section 37) have no tab yet; only the teleporter is there.
- **Original-Modus** (Playbook Abschnitt 11) gibt es in nfsu noch nicht; das Menü enthält ohnehin nur Einstellungen.
- **Sprache**: Beschriftungen sind englisch wie der Launcher; die Hooks des Gerüsts erlauben später eine Übersetzung.
- **Spielstände**: nur "Save career now"; das Wählen und Laden von Profilen läuft über die Menüs des Originals (`frontend/spielerprofile.md`).
- Nur die erste Taste jeder Aktion ist im Menü belegbar; zweite Taste und Joystick bleiben im Launcher und im OPTIONS-Menü des Spiels.

## Aufbau

| Datei | Aufgabe |
|---|---|
| anvil `include/re/menu.h` | Gerüst (Änderungen in anvil) |
| `engine/config/menu_entries.*` | Zeilen, Beschriftung, Verbindung zu `Settings`, ohne Fenster |
| `app/internal_menu.*` | Tasten, Zeichnen, Übernehmen, Aktion "Save career now" |
| `app/main.cpp` | `InternalMenu::frame` vor dem Modus (offen: Spiel steht), `draw` danach |
| `app/teleporter.*`, `engine/frontend/teleport.*` | the jumps, the list of tracks and events, the copied career |
| `tests/test_internal_menu.cpp` | Zeilen, Werte hin und zurück, Navigation, Tastenbelegung |
| `tests/test_teleport.cpp`, `tests/test_teleport_keys.cpp` | rows, list, copied career; jumps in the real program with key events (Windows and Linux) |
