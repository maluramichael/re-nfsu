# Launcher (re-nfsu-launcher.exe)

Karte 3354. Vorgaben: re-playbook `HANDBUCH.md` Abschnitte 10, 11, 14 und 18. Aufbau nach dem Launcher in re-sacredgold (`launcher/`, `docs/launcher.md` dort, eigener Code desselben Autors).

Ein Win32-Dialog mit fünf Reitern, gebaut wie die Engine (v141_xp, statische Runtime, Subsystem 5.01). Er liegt neben `nfsu.exe` (nach dem Setup in `%LOCALAPPDATA%\Programs\re-nfsu`, beim Entwickeln in `.local/bin`). Die Oberfläche ist englisch (`HANDBUCH.md` Abschnitt 2), die Reiter heißen "Game", "Graphics", "Developer", "Sound and game" und "Controls". Unten stehen "Play", "Save" und "Exit". "Play" speichert, startet `nfsu.exe` und schließt den Launcher. "Exit" speichert nicht.

## Wo was gespeichert wird

| Datei | Inhalt | Code |
|---|---|---|
| `nfsu.ini` neben `nfsu.exe` | alles, wofür die Engine einen Schlüssel hat: `window`, `fullscreen`, `width`, `height`, `integer`, `borders`, `skip_intro`, `traffic` und die Schlüssel des OPTIONS-Menüs (`engine/config/game_options.cpp`) | `engine/config/settings.cpp`, derselbe wie im Spiel, unbekannte Schlüssel bleiben |
| `launcher.ini` daneben | Spielordner (nur wenn er von der Vorgabe abweicht), die Startschalter vom Reiter "Developer" außer den einmaligen (siehe unten), "Also pass display and intro settings as switches" | `launcher/launcher_logic.cpp` |

Einmalige Schalter merkt sich der Launcher nicht: `-background`, `-shot`, `-shot-at`, `-quit`, `-turbo`, `-autopilot`, `-autopilot-from`, `-autopilot-to` und alle `-showcase*` (`one_time_switches()`) gelten für den nächsten Start aus dem offenen Launcher, stehen aber nie in `launcher.ini` und werden aus einer älteren Datei nicht gelesen. Sonst startete das nächste "Play" unsichtbar, beendete sich von selbst oder führte den Autopiloten statt des Spiels aus. `-autopilot-from` und `-autopilot-to` ohne `-autopilot` lehnt die Engine ab. Der Test `launcher_forgets_one_time_switches` hält die Liste fest.

Startschalter ohne ini-Schlüssel hängt der Launcher beim Start an. Das Fenster des Spiels schreibt Modus und Größe beim Beenden selbst in `nfsu.ini` zurück.

## Spielordner

Vorgabe in dieser Reihenfolge (`engine/config/game_folder.cpp`, auch das Setup nutzt ihn): `-data`, `launcher.ini`, Apps-Eintrag des Setups (Wert `GameDir`), Eintrag von EA (`HKLM\SOFTWARE\EA GAMES\Need For Speed Underground`, Wert `Install Dir`, als 32-Bit-Programm unter `WOW6432Node`), Ordner der Exe, falls dort das Spiel liegt. Genommen wird der erste Kandidat mit allen Pflichtdateien, sonst der erste überhaupt, damit man sieht, was fehlt. Fehlt etwas, bleibt "Play" aus. Die Pflichtdateien stehen in `docs/installer.md`.

## Bedienelemente

Jede Einstellung und jeder Startschalter von `nfsu.exe` hat ein Bedienelement. Der Test `launcher_covers_every_switch_and_ini_key` liest dafür `app/options.cpp` und die Schlüssel aus `format_settings`: Kommt ein Schalter oder Schlüssel dazu, schlägt er fehl, bis der Launcher ihn kennt. Beim Start prüft der Launcher zusätzlich, dass jeder Eintrag seiner Tabelle ein Feld im Dialog hat (Log, Exitcode 1 im Testlauf).

| Reiter | Bedienelement | Schalter bzw. Schlüssel |
|---|---|---|
| Game | Game folder mit "Browse..." | `-data` |
| Game | Skip intro movies | `skip_intro` (`-skipintro`, `-intro`) |
| Game | Traffic as in the original | `traffic` = `original` oder `off` |
| Graphics | Window mode | `window` (`-window`) |
| Graphics | Alt+Enter switches to | `fullscreen` |
| Graphics | Window size (w x h) | `width`, `height` (`-res`) |
| Graphics | Whole-number interface scaling | `integer` (`-integer`) |
| Graphics | Borders around menu | `borders` (`-borders`) |
| Developer | Mode, Track, Car | `-mode`, `-track`, `-car` |
| Developer | Event, Laps, Opponents | `-event`, `-laps`, `-opponents` |
| Developer | Difficulty, Tuning, Reverse | `-difficulty`, `-tune`, `-reverse` |
| Developer | Paint, Rims, Traffic (None, Light, Medium, Heavy) | `-paint`, `-rim`, `-traffic 0..3` |
| Developer | AI drives, Mute, Debug, Show collision walls | `-autodrive`, `-mute`, `-debug`, `-walls` |
| Developer | Time scale, Camera, Menu keys, Movie, Save file, Profiles | `-speed`, `-cam`, `-keys`, `-movie`, `-career`, `-profiles` |
| Developer | Background mode, Screenshot to, at second | `-background`, `-shot`, `-shot-at` |
| Developer | Quit after, Fixed time step, Turbo | `-quit`, `-fixed-dt`, `-turbo` |
| Developer | Career event, Over-car (Leistung,Griff) | `-event-id`, `-overcar` |
| Developer | Autopilot from event, to event | `-autopilot-from`, `-autopilot-to` |
| Developer | Autopilot, Showcase, Showcase window, Showcase speed, Showcase sound, Showcase hold, No music, Video to | `-autopilot`, `-showcase`, `-showcase-record`, `-showcase-window`, `-showcase-speed`, `-showcase-sound`, `-showcase-hold`, `-showcase-nomusic` |
| Sound and game | sechs Lautstärken (0 bis 10) | `volume_master`, `volume_speech`, `volume_music`, `volume_sfx`, `volume_car`, `volume_tire` |
| Sound and game | Transmission, Speedometer units, Track map, Drive camera, Jump camera | `transmission`, `speed_units`, `track_map`, `drive_camera`, `jump_camera` |
| Sound and game | HUD gauges, HUD position, HUD leader board, HUD lap info | `hud_gauges`, `hud_position`, `hud_leader_board`, `hud_lap_info` |
| Controls | eine Zeile je Aktion: erste Taste, zweite Taste, Joystick-Eingang | `bind_*` |

Die Felder der letzten beiden Reiter entstehen zur Laufzeit aus `option_fields()` (`launcher/option_page.cpp`), ein neuer Schlüssel dort hat damit sofort sein Feld.

"Skip intro movies" betrifft nur die Filme vor dem Hauptmenü, die Story-Filme der Karriere laufen immer (`docs/module-movies.md`). Die Auswahlfelder für Strecke und Auto füllt der Launcher aus dem Spielordner (`engine/validation/inventory`), man kann auch frei tippen. "(Default)" und leere Felder erzeugen keinen Schalter. Unten auf dem Reiter steht die Kommandozeile, die "Play" bauen würde. Sind Entwicklerschalter gesetzt, nennt der Reiter "Game" sie, damit ein gespeicherter Schalter nicht unbemerkt mitläuft.

Mit `-background`, `-shot`, `-quit` oder `-turbo` liest die Engine `nfsu.ini` nicht (feste Anzeige für Testbilder). Dafür gibt es den Haken "Pass display and intro too": dann hängen `-window`, `-res`, `-integer`, `-borders` und `-skipintro` bzw. `-intro` mit an, bei `traffic = off` auch `-traffic 0` (wenn auf dem Reiter keine Stufe gewählt ist).

Werte werden vor dem Speichern und Starten geprüft. Zahlen dürfen ein Komma haben, die Engine bekommt einen Punkt.

Mods gibt es nicht, die Engine hat noch keine Mod-Schnittstelle.

## Testschalter

`re-nfsu-launcher.exe [-data <ordner>] [-config <ordner>] [-tab 0..4] [-save] [-play] [-background] [-shot <bild.png>] [-quit]`

- `-background`, `-shot` und `-quit` schalten den Hintergrundmodus ein: Fenster ohne Aktivierung hinter allen anderen, keine MessageBox, Fehler nach `launcher.log` und Exitcode 1. Die gestartete Engine erbt `NFSU_BACKGROUND`.
- Im Hintergrundmodus speichert der Launcher nur mit `-config`, dann liegen `nfsu.ini`, `launcher.ini` und `launcher.log` in diesem Ordner. So überschreibt kein Testlauf die Einstellungen des Spielers.
- `-tab` wählt den Reiter, `-save` drückt "Save", `-play` drückt "Play".
- `-shot` nimmt den Fensterinhalt per `PrintWindow` als PNG auf (`engine/validation/png`).

## Aufbau

| Datei | Aufgabe |
|---|---|
| `launcher/launcher_logic.*` | Tabelle der Schalter, Prüfung, Kommandozeile, `launcher.ini`. Ohne Fenster, im Test |
| `launcher/controls.*` | Bedienelemente mit den Daten verbinden |
| `launcher/option_page.*` | Reiter "Sound and game" und "Controls" |
| `launcher/main.cpp` | Fenster, Reiter, Speichern, Spielen |
| `winui/` | mit dem Setup geteilt: Dialogschleife, Testschalter, Texte, Befund zum Spielordner, Icon, Ordnerwahl, Manifest |
| `engine/config/` | `nfsu.ini` und Spielordner, geteilt mit Spiel, Setup und Test |

## Geprüft (06.12.2026, Entwicklungsrechner, Windows 11)

- `nfsu_test`, Fälle `launcher_*`: 40 Prüfungen, 0 Fehler. Darunter die Kommandozeile mit allen 27 Schaltern, mit `CommandLineToArgvW` zerlegt und mit `parse_options` der Engine gelesen. Gegenprobe: ein zusätzlicher Schalter in `app/options.cpp` lässt den Abdeckungstest fehlschlagen.
- Alle drei Reiter (englische Oberfläche) mit `-background -shot` aufgenommen und angesehen, leer und mit geladenen Werten, dazu fehlender Spielordner und eine lange Fehlermeldung. Das Fenster war dabei nie im Vordergrund.
- `-save` mit `-config`: `nfsu.ini` und `launcher.ini` wie erwartet, ein unbekannter Schlüssel blieb erhalten.
- `-play`: Die Engine startete im Hintergrund mit den Schaltern (Rennen auf 1003, SKYLINE, 2 Gegner), speicherte das Bild und war nie im Vordergrund.
- `dumpbin`: Subsystem 5.01, keine Importe von d3d9, dsound oder dinput8.
- Nicht geprüft: Bedienung von Hand (Maus, Tastatur, "Durchsuchen...", Wechsel der Reiter per Klick), Meldungsfenster, XP.

## Offen

- Kein Kopf mit Bild aus den Spieldaten (`HANDBUCH.md` Abschnitt 11).
- Lack und Felge sind freie Textfelder, keine Auswahllisten.
- Auf XP noch nicht gelaufen.
