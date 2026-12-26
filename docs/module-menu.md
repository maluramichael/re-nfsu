# Internes Menü (Karte 3798)

Nach Playbook Abschnitt 37: ein Menü im laufenden Spiel, in dem man Einstellungen direkt ändert. Das Gerüst (`re::menu::Menu`, `include/re/menu.h`, Zeilen als Daten, Navigation, Tastenfang, Zeichnen über Rückrufe) kommt aus anvil; nfsu liefert die Zeilen, die Ini-Anbindung und das Zeichnen.

## Bedienung

- **F10** öffnet und schließt es (Escape oder Rücktaste schließen ebenfalls und wirken bis zum Loslassen nicht auf den Bildschirm darunter). Die Taste ist einstellbar: im Menü selbst (Reiter Controls, Zeile "Internal menu (in game)", Enter, dann die neue Taste; Escape bricht ab) und im Launcher (Reiter Controls, Schlüssel `bind_menu` in `nfsu.ini`).
- Hoch und runter wählen die Zeile, links und rechts ändern den Wert (gehaltene Taste wiederholt), Bild hoch und Bild runter oder Tab wechseln den Reiter, Enter aktiviert Aktionen und Tastenzeilen.
- Solange es offen ist, steht das Spiel still, Eingaben gehen nicht an den Modus (Tastenfreigaben und getippte Zeichen werden verworfen), Escape schließt nicht das Fenster, die Maus wird freigegeben.
- Gezeichnet wird als eigene Textur über dem Spiel (GDI-Text wie die Anzeige des Autopiloten), mindestens 512 x 512 Pixel, bei großem Fenster größer.

## Reiter

| Reiter | Zeilen | Schlüssel in `nfsu.ini` |
|---|---|---|
| Interface | Ganzzahl-Skalierung, Ränder | `integer`, `borders` |
| Graphics | Fenstermodus, Ziel von Alt+Enter | `window`, `fullscreen` |
| Sound | sechs Lautstärken | `volume_*` |
| Game | Intro überspringen, Verkehr, Getriebe, Einheiten, Streckenkarte, Kamera, Sprungkamera, vier HUD-Anzeigen | `skip_intro`, `traffic`, `transmission`, `speed_units`, `track_map`, `drive_camera`, `jump_camera`, `hud_*` |
| Controls | erste Taste jeder Aktion, Menütaste | `bind_*` (Platz 1), `bind_menu` |
| Saves | "Save career now" | schreibt den Spielstand des aktuellen Profils |

Die Tabelle steht einmal in `engine/config/menu_entries.cpp`. Der Test `internal_menu_covers_option_fields` hält sie gleich mit `option_fields()`: Kommt ein Schlüssel des OPTIONS-Menüs dazu, schlägt er fehl, bis das interne Menü eine Zeile hat. Der Launcher erzeugt seine Felder aus derselben Liste, `bind_menu` steht dort automatisch auf dem Reiter "Controls".

## Speichern

Beim Schließen gehen die Werte in die laufenden Einstellungen (Lautstärke wirkt sofort, Fenstermodus über `Display::request`) und die **geänderten** Zeilen in `nfsu.ini`; unveränderte werden nicht geschrieben, damit Schalter der Kommandozeile (`-res`, `-skipintro`) nicht dauerhaft werden. Unbekannte Schlüssel der Datei bleiben. Eine Aktion auf eine Taste, die schon die Menütaste ist, wird abgelehnt (sonst stünde man ohne Menü da); die Menütaste nimmt die Taste dagegen einer Aktion des Spiels weg.

## Wann es nie öffnet

Im Hintergrundmodus, mit `-autopilot`, `-showcase`, `-turbo` und `-shot` (Playbook Abschnitt 18 und 30). Für Prüfläufe öffnet `NFSU_OPEN_MENU=1` es auch dort gleich beim Start (kein Schalter, kein Launcher-Feld): `NFSU_OPEN_MENU=1 NFSU_BACKGROUND=1 nfsu.exe -data <spiel> -shot menu.bmp -shot-at 3`.

## Bewusste Lücken

- **Entwickler-Reiter** (Cheats, Teleporter, Entwicklerschalter, Playbook Abschnitt 37) gibt es noch nicht: Der Launcher hat keine Freischaltung dafür, und das Spiel hat keine Cheats. Das Gerüst unterstützt Zeilen mit `developer = true` (nur nach `set_developer(true)`).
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
| `tests/test_internal_menu.cpp` | Zeilen, Werte hin und zurück, Navigation, Tastenbelegung |
