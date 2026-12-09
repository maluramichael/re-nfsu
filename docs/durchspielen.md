# Durchspielen mit dem Autopiloten

Der Autopilot spielt das Spiel vom Programmstart an mit denselben Eingaben wie ein Spieler: Menütasten und Zeichen in den Menüs, im Rennen Lenken, Gas, Bremse, Handbremse, Schalten, Nitro und "Zurücksetzen" als Gamepad. Er liest den Bildschirm und den Spielzustand nur, um die nächste Eingabe zu wählen. Er setzt keinen Zustand, überspringt kein Event und wertet nichts um (Karte 3542, Playbook Abschnitt 30).

## Aufruf

```
pwsh -File tools/build.ps1
pwsh -File tools/autopilot.ps1                      # voller Lauf mit frischem Profil
pwsh -File tools/autopilot.ps1 -To 8                # bis Event 8 gewonnen ist (oder NFSU_PLAY_TO)
pwsh -File tools/autopilot.ps1 -From 23 -To 30      # ab Event 23 mit dem Schnappschuss des letzten Laufs
```

Unsichtbar, ohne Fokus und Ton, im Zeitraffer (`-turbo`). Log und Profil liegen in `.local/autopilot/`. Exit 0 heißt: Ziel erreicht und außer dem Über-Auto keine Hilfe. 1: Prüfung nicht bestanden, 2: Hänger oder ein Event nach acht Versuchen nicht gewonnen, 124: äußeres Zeitlimit. Zum Zusehen `nfsu.exe -data <spiel> -showcase` (`-showcase-window x,y,b,h`, `-showcase-speed`, `-showcase-sound`). Am Ende steht 10 s "fertig, Hilfen: n" (oder wo er abgebrochen hat), dann beendet sich das Programm; `-showcase-hold` lässt das Fenster offen.

## Ablauf

1. Intro mit Enter überspringen, Profil "Autopilot" mit Namenseingabe anlegen, Hauptmenü, GO UNDERGROUND.
2. Vor jedem Event fehlende freie Leistungsteile über CUSTOMIZE, PERFORMANCE kaufen.
3. Verlangt ein offenes Turnier Rufsterne (ab Event 14), Optikteile über CUSTOMIZE, VISUAL kaufen: Karosserie, Zubehör und Felgen, jeweils das Teil mit den meisten Punkten je Dollar, mit der Rückfrage vor dem Kauf. Lack, Vinyls und Aufkleber kauft er nicht.
4. Karte, Briefing (MEDIUM), Rennen, Seiten nach dem Rennen. Verloren: Neustart über die Knöpfe nach dem Rennen, jedes Mal mit anderer Fahrweise, höchstens acht Versuche.
5. Nach jedem Event abmelden, Profil neu laden, Stand vergleichen, Schnappschuss für `-From` ablegen.
6. Nach dem Finale den Glückwunsch bestätigen, OPTIONS, CREDITS bis zur letzten Zeile.

Hänger erkennt er selbst (Menü 90 s ohne Änderung, Rennen 120 s ohne Fortschritt: Neustart über die Pause, 900 s Rennzeit) und schreibt Bildschirm oder Event und den Zustand ins Log.

## Module

| Datei | Aufgabe |
|---|---|
| `engine/autopilot/autopilot` | Ablauf, Zählung, Hänger, Ergebniszeile |
| `engine/autopilot/menu_pilot` | Menütasten und Einkauf |
| `engine/autopilot/race_pilot` | Rennen: wählt den Fahrer, holt im Drift ein festgefahrenes Auto heraus |
| `engine/autopilot/road_planner` | Rundkurs, Sprint, Knockout, Zeitfahrt: fahrbare Linie mit Probefahrten |
| `engine/autopilot/drag_planner` | Drag: Probefahrten mit der Spurwahl des Spiels |
| `engine/autopilot/drift_planner` | Drift: Probefahrten mit Kopien des Autos und der Wertung |
| `engine/autopilot/parallel` | verteilt die Probefahrten auf höchstens sechs Kerne |
| `app/autopilot_glue` | tippt die Tasten ins Fenster, reicht das Gamepad ins Rennen |

### Wie er fährt

Alle Fahrer arbeiten gleich: Sie kopieren das eigene Auto, fahren mit der echten Fahrphysik und den Wänden ein paar Sekunden voraus, vergleichen die Wahlen und drücken die Tasten der besten. Verkehr und Gegner denken sie mit gleichem Tempo weiter. Im Drag läuft dazu eine Kopie der Spurwahl mit (`DragRace::with_player`), im Drift eine Kopie der Wertung (`RaceSimulation::drift_clock`). Die Kopien ändern am Rennen nichts. Ein Mensch kann so nicht rechnen: Der Autopilot belegt, dass es mit den Tasten eines Spielers eine Fahrt zum Sieg gibt, nicht, wie schwer sie ist.

Zwei Befunde, die den Fahrer ausmachen:

- Wandberührungen darf die Probefahrt nicht extra bestrafen, das verlorene Tempo steckt schon in der Physik. Mit Strafe war er auf den Zeitfahrten bis zu 15 s langsamer.
- Der Drift-Fahrer blickt nach der gehaltenen ersten Eingabe 1,2 s zurück zur Linie voraus (`kFollowSteps` 72). Mit 0,6 s fuhr er sich auf 1306 fest (Event 86: Platz 2 bis 4 in acht Versuchen, 17 Zurücksetzer). Mit 1,2 s gewinnt er 13, 44, 65 und 86 im ersten oder zweiten Versuch (Messfahrten `NFSU_PILOT_EVENT`, vorher brauchten 13 und 44 drei Versuche).
- Das Linientempo wird am Serienauto gemessen: Mit dem Griff des Über-Autos dreht sich das Messauto schon bei wenig Lenkung.

## Hilfen

Eine: das Über-Auto, nur das Spielerauto, Motormoment mal 3 und Griff mal 2,2 (`-overcar`, Faktoren 1 bis 3). Sie steht in der Ergebniszeile. Wiederholen, Neustart und Zurücksetzen sind Funktionen des Spiels; ihre Zahl steht dort auch.

## Stand

Lauf von vorn am 07.12.2026 mit frischem Profil (`tools/autopilot.ps1 -To 72`, MEDIUM, 38 Minuten echt für 5 Stunden 7 Minuten Spielzeit): **72 von 112 Events gewonnen.** Der Lauf endete an der vorgegebenen Grenze, nicht an einem Hindernis. Finale und Abspann hat noch kein Lauf erreicht.

Ergebniszeile: 72 Events gefahren, 72 gewonnen, 9 verloren, 10 wiederholt, 100 Etappen, 195 mal zurückgesetzt, 72 mal gespeichert und neu geladen (Stand jedes Mal gleich), Hilfen: 1 (Über-Auto Leistung x3, Griff x2.2).

65 Events im ersten Versuch. Mehr Versuche brauchten:

| Event | Art | Versuche |
|---|---|---|
| 13 | Drift | 3 |
| 17 | Drag | 2 |
| 29 | Drag | 2 |
| 44 | Drift, Strecke 1305 (fährt sich einmal fest) | 3 |
| 47 | Zeitfahrt (128,7 s und 133,7 s, dann 125,0 s bei Limit 128 s) | 3 |
| 58 | Knockout | 2 |
| 65 | Drift | 2 |

Zeitfahrten: Event 7 in 100,3 s (Limit 105), 15 in 155,4 s (162), 26 in 133,8 s (156), 47 in 125,0 s (128), 68 in 131,4 s. Für Rufsterne hat er zwölf Optikteile gekauft.

Die Zeitlimits, Gegner und Regeln sind unverändert. Der Rest des Wegs ab Event 73 (samt Finale, Glückwunsch und Abspann) ist nur im Logiktest `autopilot_menus` mit vorgegebenen Rennergebnissen geprüft. Der Test belegt auch den Einkauf nur bis zwei Rufsterne; Turnier 102 verlangt vier, und ob Karosserie, Zubehör und Felgen dafür reichen, ist nicht gemessen.

Lauf von vorn am 09.12.2026 (MEDIUM, Über-Auto, 47 Minuten echt): **84 von 112 Events gewonnen** (Events 1 bis 84 ohne Hänger, 85 gibt es nicht), dann Abbruch an **Event 86** (Drift, Strecke 1306, vier Runden): acht Versuche, Platz 2 bis 4 mit 69 bis 106 Tausend Punkten gegen etwa 90 Tausend der Sieger. Ergebniszeile: 85 Events gefahren, 84 gewonnen, 16 verloren, 18 wiederholt, 122 Etappen, 345 mal zurückgesetzt, Hilfen: 1 (Über-Auto). Mehr als einen Versuch brauchten 13 (3), 17 (2), 29 (2), 44 (3), 47 (3), 58 (2), 77 (Zeitfahrt, 3). Die Messfahrt `NFSU_PILOT_EVENT=86` zeigt das Bild: Der Drift-Fahrer schafft in 417 s nur 2,8 von 4 Runden, fährt meist 20 bis 60 km/h, hat über 1100 Wandberührungen und wird 17 mal zurückgesetzt. Auf 1306 sitzt also der Fahrer fest, nicht die Wertung (Karte 3816).

### Offen

- **Event 86** (Drift, 1306), siehe oben; danach 87 bis 112 samt Finale, Glückwunsch und Abspann.

- **Events 73 bis 112** hat noch kein Lauf von vorn erreicht. Eine Teilstrecke ab dem Schnappschuss vor Event 72 (`-From 72`) gewann 72 bis 84 (Event 75 im zweiten Versuch, Turnier 80 mit drei Rufsternen eingeschlossen) und endete dann an ihrem Zeitlimit von sieben Minuten, ohne an einem Hindernis zu hängen. Als Nachweis für den ganzen Weg zählt sie nicht. Ab Event 85 ist mit diesem Fahrer nichts gefahren.
- **Zeitfahrt 47** ist knapp: von den ersten drei Fahrweisen reicht erst die dritte, mit 3 s Reserve.
- **Drift** hängt auf 1305 an einer Stelle auch nach "Zurücksetzen" wieder fest; der Straßenfahrer holt ihn meist heraus.
- **Respots:** 195 mal "Zurücksetzen" in 100 Etappen, vor allem im Drift. Das ist eine Funktion des Spiels, aber kein sauberes Fahren.

## Messfahrten

`tests/test_pilot_event.cpp` fährt einzelne Karriere-Events mit demselben Fahrer ohne Grafik und Menüs, mit Zeitschritt und Zufallswert wie das Spiel mit `-turbo`:

```
NFSU_PILOT_EVENT=7,15 NFSU_PILOT_ATTEMPTS=4 .local/bin/nfsu_test.exe <spiel> pilot_event
```

`NFSU_PILOT_CAR=3,2.2` wählt das Über-Auto, `NFSU_PILOT_TRACE=1` schreibt jede Sekunde Ort und Tempo. Das ist ein Messwerkzeug und kein Nachweis: Die Events davor gelten als gewonnen, Leistungsteile sind ohne Menü gekauft, und die Rufsterne werden nicht geprüft. Die Zeitlupe der Sprungkamera gibt es nur im Spiel, einzelne Zeiten weichen deshalb ab.

## Was fehlt

- **Prolog (Event 0).** Das Original zeigt bei GO UNDERGROUND `MU_UG_Explained` und fährt den Prolog (Filme `01_DAY`, `02_FAN`, Rundkurs 1003, 2 Runden). Die Engine nimmt den Überspring-Pfad, den das Original nur mit einem Entwicklerschalter geht ([0x735e74]). Der Autopilot kann ihn deshalb nicht spielen.
- **Rangliste nach dem Finale** (`MU_UG_RankScreen.fng`) gibt es nicht.
- Den Abspann startet das Original nach dem Finale nicht von selbst; der Autopilot öffnet ihn wie ein Spieler über OPTIONS, CREDITS.
