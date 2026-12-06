# Launcher (re-nfsu-launcher.exe)

Karte 3354. Vorgaben: re-playbook `HANDBUCH.md` Abschnitte 10, 11, 14 und 18. Aufbau nach dem Launcher in re-sacredgold (`launcher/`, `docs/launcher.md` dort, eigener Code desselben Autors).

Ein Win32-Dialog mit drei Reitern, gebaut wie die Engine (v141_xp, statische Runtime, Subsystem 5.01). Er liegt neben `nfsu.exe` (nach dem Setup in `%LOCALAPPDATA%\Programs\re-nfsu`, beim Entwickeln in `.local/bin`). Unten stehen "Spielen", "Speichern" und "Beenden". "Spielen" speichert, startet `nfsu.exe` und schließt den Launcher. "Beenden" speichert nicht.

## Wo was gespeichert wird

| Datei | Inhalt | Code |
|---|---|---|
| `nfsu.ini` neben `nfsu.exe` | alles, wofür die Engine einen Schlüssel hat: `window`, `fullscreen`, `width`, `height`, `integer`, `borders`, `skip_intro` | `engine/config/settings.cpp`, derselbe wie im Spiel, unbekannte Schlüssel bleiben |
| `launcher.ini` daneben | Spielordner (nur wenn er von der Vorgabe abweicht), die Startschalter vom Reiter Entwickler, "Anzeige und Intro auch als Schalter mitgeben" | `launcher/launcher_logic.cpp` |

Startschalter ohne ini-Schlüssel hängt der Launcher beim Start an. Das Fenster des Spiels schreibt Modus und Größe beim Beenden selbst in `nfsu.ini` zurück.

## Spielordner

Vorgabe in dieser Reihenfolge (`engine/config/game_folder.cpp`, auch das Setup nutzt ihn): `-data`, `launcher.ini`, Apps-Eintrag des Setups (Wert `GameDir`), Eintrag von EA (`HKLM\SOFTWARE\EA GAMES\Need For Speed Underground`, Wert `Install Dir`, als 32-Bit-Programm unter `WOW6432Node`), Ordner der Exe, falls dort das Spiel liegt. Genommen wird der erste Kandidat mit allen Pflichtdateien, sonst der erste überhaupt, damit man sieht, was fehlt. Fehlt etwas, bleibt "Spielen" aus. Die Pflichtdateien stehen in `docs/installer.md`.

## Bedienelemente

Jede Einstellung und jeder Startschalter von `nfsu.exe` hat ein Bedienelement. Der Test `launcher_covers_every_switch_and_ini_key` liest dafür `app/options.cpp` und die Schlüssel aus `format_settings`: Kommt ein Schalter oder Schlüssel dazu, schlägt er fehl, bis der Launcher ihn kennt. Beim Start prüft der Launcher zusätzlich, dass jeder Eintrag seiner Tabelle ein Feld im Dialog hat (Log, Exitcode 1 im Testlauf).

| Reiter | Bedienelement | Schalter bzw. Schlüssel |
|---|---|---|
| Spiel | Spielordner mit "Durchsuchen..." | `-data` |
| Spiel | Intro-Filme überspringen | `skip_intro` (`-skipintro`, `-intro`) |
| Grafik | Fenstermodus | `window` (`-window`) |
| Grafik | Vollbild mit Alt+Enter | `fullscreen` |
| Grafik | Fenster: Breite x Höhe | `width`, `height` (`-res`) |
| Grafik | Oberfläche ganzzahlig skalieren | `integer` (`-integer`) |
| Grafik | Ränder um das Menü | `borders` (`-borders`) |
| Entwickler | Modus, Strecke, Auto | `-mode`, `-track`, `-car` |
| Entwickler | Rennart, Runden, Gegner | `-event`, `-laps`, `-opponents` |
| Entwickler | Schwierigkeit, Tuning, rückwärts | `-difficulty`, `-tune`, `-reverse` |
| Entwickler | Lack, Felge | `-paint`, `-rim` |
| Entwickler | KI fährt, Test-Pilot, Ton aus, Debug, Kollisionswände | `-autodrive`, `-testpilot`, `-mute`, `-debug`, `-walls` |
| Entwickler | Zeitraffer, Kamera, Menütasten, Spielstand | `-speed`, `-cam`, `-keys`, `-career` |
| Entwickler | Hintergrundmodus, Bild speichern, bei Sekunde | `-background`, `-shot`, `-shot-at` |
| Entwickler | Beenden nach, Feste Schrittweite | `-quit`, `-fixed-dt` |

Die Auswahlfelder für Strecke und Auto füllt der Launcher aus dem Spielordner (`engine/validation/inventory`), man kann auch frei tippen. "(Standard)" und leere Felder erzeugen keinen Schalter. Unten auf dem Reiter steht die Kommandozeile, die "Spielen" bauen würde. Sind Entwicklerschalter gesetzt, nennt der Reiter Spiel sie, damit ein gespeicherter Schalter nicht unbemerkt mitläuft.

Mit `-background`, `-shot` oder `-quit` liest die Engine `nfsu.ini` nicht (feste Anzeige für Testbilder). Dafür gibt es den Haken "Anzeige und Intro auch als Schalter mitgeben": dann hängen `-window`, `-res`, `-integer`, `-borders` und `-skipintro` bzw. `-intro` mit an.

Werte werden vor dem Speichern und Starten geprüft. Zahlen dürfen ein Komma haben, die Engine bekommt einen Punkt.

Mods gibt es nicht, die Engine hat noch keine Mod-Schnittstelle.

## Testschalter

`re-nfsu-launcher.exe [-data <ordner>] [-config <ordner>] [-tab 0..2] [-save] [-play] [-background] [-shot <bild.png>] [-quit]`

- `-background`, `-shot` und `-quit` schalten den Hintergrundmodus ein: Fenster ohne Aktivierung hinter allen anderen, keine MessageBox, Fehler nach `launcher.log` und Exitcode 1. Die gestartete Engine erbt `NFSU_BACKGROUND`.
- Im Hintergrundmodus speichert der Launcher nur mit `-config`, dann liegen `nfsu.ini`, `launcher.ini` und `launcher.log` in diesem Ordner. So überschreibt kein Testlauf die Einstellungen des Spielers.
- `-tab` wählt den Reiter, `-save` drückt "Speichern", `-play` drückt "Spielen".
- `-shot` nimmt den Fensterinhalt per `PrintWindow` als PNG auf (`engine/validation/png`).

## Aufbau

| Datei | Aufgabe |
|---|---|
| `launcher/launcher_logic.*` | Tabelle der Schalter, Prüfung, Kommandozeile, `launcher.ini`. Ohne Fenster, im Test |
| `launcher/controls.*` | Bedienelemente mit den Daten verbinden |
| `launcher/main.cpp` | Fenster, Reiter, Speichern, Spielen |
| `winui/` | mit dem Setup geteilt: Dialogschleife, Testschalter, Texte, Icon, Ordnerwahl, Manifest |
| `engine/config/` | `nfsu.ini` und Spielordner, geteilt mit Spiel, Setup und Test |

## Geprüft (06.12.2026, Entwicklungsrechner, Windows 11)

- `nfsu_test`, Fälle `launcher_*`: 38 Prüfungen, 0 Fehler. Darunter die Kommandozeile mit allen 25 Schaltern, mit `CommandLineToArgvW` zerlegt und mit `parse_options` der Engine gelesen. Gegenprobe: ein zusätzlicher Schalter in `app/options.cpp` lässt den Abdeckungstest fehlschlagen.
- Alle drei Reiter mit `-background -shot` aufgenommen und angesehen, leer und mit geladenen Werten. Das Fenster war dabei nie im Vordergrund.
- `-save` mit `-config`: `nfsu.ini` und `launcher.ini` wie erwartet, ein unbekannter Schlüssel blieb erhalten.
- `-play`: Die Engine startete im Hintergrund mit den Schaltern (Rennen auf 1003, SKYLINE, 2 Gegner), speicherte das Bild und war nie im Vordergrund.
- `dumpbin`: Subsystem 5.01, keine Importe von d3d9, dsound oder dinput8.
- Nicht geprüft: Bedienung von Hand (Maus, Tastatur, "Durchsuchen...", Wechsel der Reiter per Klick), Meldungsfenster, XP.

## Offen

- Kein Kopf mit Bild aus den Spieldaten (`HANDBUCH.md` Abschnitt 11).
- Lack und Felge sind freie Textfelder, keine Auswahllisten.
- Auf XP noch nicht gelaufen.
