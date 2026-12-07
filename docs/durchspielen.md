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
2. Vor jedem Event fehlende freie Teile über CUSTOMIZE, PERFORMANCE im Shop kaufen.
3. Karte, Briefing (MEDIUM), Rennen, Seiten nach dem Rennen. Verloren: Neustart über die Knöpfe nach dem Rennen, jedes Mal mit anderer Fahrweise, höchstens acht Versuche.
4. Nach jedem Event abmelden, Profil neu laden, Stand vergleichen, Schnappschuss für `-From` ablegen.
5. Nach dem Finale den Glückwunsch bestätigen, OPTIONS, CREDITS bis zur letzten Zeile.

Hänger erkennt er selbst (Menü 90 s ohne Änderung, Rennen 120 s ohne Fortschritt: Neustart über die Pause, 900 s Rennzeit) und schreibt Bildschirm oder Event und den Zustand ins Log.

## Module

| Datei | Aufgabe |
|---|---|
| `engine/autopilot/autopilot` | Ablauf, Zählung, Hänger, Ergebniszeile |
| `engine/autopilot/menu_pilot` | Menütasten und Einkauf |
| `engine/autopilot/race_pilot` | Rennen: wählt den Fahrer, Drag selbst |
| `engine/autopilot/road_planner` | Rundkurs, Sprint, Knockout: fahrbare Linie mit Probefahrten |
| `engine/autopilot/drift_planner` | Drift: Probefahrten mit Kopien des Autos |
| `app/autopilot_glue` | tippt die Tasten ins Fenster, reicht das Gamepad ins Rennen |

Seit Karte 3524 verlangen zehn Turniere (ab Event 14) Rufsterne. Der Autopilot kauft nur Leistungsteile; er lässt ein gesperrtes Turnier liegen, solange andere Events offen sind, und meldet sonst "kein fahrbares Event auf der Karte". Der Logiktest `autopilot_menus` kommt nicht an diese Stelle. Seit derselben Karte gelten außerdem alle Beläge der Strecken (Zeiten oben noch ohne sie gemessen).

## Hilfen

Eine: das Über-Auto, nur das Spielerauto, Motormoment mal 1,8 und Griff mal 2,2 (`-overcar`, Faktoren 1 bis 3). Sie steht in der Ergebniszeile. Wiederholen, Neustart und Zurücksetzen sind Funktionen des Spiels; ihre Zahl steht dort auch.

## Stand

Voller Lauf am 07.12.2026 (`tools/autopilot.ps1`, MEDIUM, 102 s echt für 43 Minuten Spielzeit): **6 von 112 Events, Abbruch bei Event 7.** Finale und Abspann hat noch kein Lauf erreicht.

| Event | Art | Ergebnis |
|---|---|---|
| 1 | Rundkurs | gewonnen, 1. Versuch |
| 2 | Sprint | gewonnen, 2. Versuch |
| 3 | Drift | gewonnen, 1. Versuch (18951 Punkte) |
| 4 | Drag | gewonnen, 1. Versuch |
| 5 | Knockout | gewonnen, 1. Versuch |
| 6 | Turnier, 3 Etappen | gewonnen, 1. Versuch |
| 7 | Zeitfahrt, 1102 rückwärts | **verloren nach 8 Versuchen:** beste Zeit 115,6 s, Limit 105 s (EASY 115 s) |

Ergebniszeile: 7 Events gefahren, 6 gewonnen, 9 verloren, 8 wiederholt, 17 Etappen, 6 mal zurückgesetzt, 6 mal gespeichert und neu geladen (Stand jedes Mal gleich), Hilfen: 1.

Der Rest des Wegs (Einkauf im Shop, Finale, Glückwunsch, Abspann) ist nur im Logiktest `autopilot_menus` mit vorgegebenen Rennergebnissen geprüft.

### Was hinter Event 7 wartet

Messfahrt ohne Grafik mit demselben Fahrer, nicht der Autopilot-Lauf: Das Messwerkzeug hat verlorene Events als gewonnen gezählt, um weiterzukommen, bis zu sechs Versuche je Etappe. Gemessen bis Event 49 (Stand vor dem Merge der Style-Punkte, Werkzeug nicht eingecheckt). Von den Events 8 bis 49 scheiterten:

| Event | Art | Befund |
|---|---|---|
| 15 | Zeitfahrt, 1104 | beste 196,4 s, Limit 162 s |
| 18 | Drift, 1302 | 34274 Punkte, Sieger 37263 |
| 20 | Turnier, 4. Etappe Drag 1206 | Totalschaden oder Motorschaden in jedem Versuch |
| 26 | Zeitfahrt, 1105 | beste 173,2 s, Limit 156 s |
| 35, 37 | Rundkurs, 1006 rückwärts und 1005 rückwärts | kommt in 420 s nicht ins Ziel |
| 47 | Zeitfahrt, 1103 rückwärts | beste 164,4 s, Limit 128 s |

Aus einer älteren Messfahrt (vor den Korrekturen an Drag und Gegenlenken), seitdem nicht neu gemessen: Drift in 50 und 64 zu wenige Punkte, Drag 55 Totalschaden (nur mit Über-Auto 3,0/3,0 gewonnen). Ab Event 65 ist nichts gemessen.

### Offen am Fahrer

- **Zeitfahrten** sind zu langsam. Der Straßenfahrer bremst und lenkt zu vorsichtig und dreht sich mit dem Über-Auto; ein stärkeres Über-Auto allein hilft nicht (Event 7 mit Faktor 3: 113,9 bis 127 s). Der Prüffahrer der Zeitfahrten (`LineDriver`) ist ohne Über-Auto auch nicht schnell genug (133,6 s) und kommt mit ihm nicht ins Ziel.
- **Straße:** auf 1005 und 1006 rückwärts bleibt er hängen und setzt immer wieder an derselben Stelle zurück.
- **Drift:** die Suche schaut nur 1 s voraus und kennt den Multiplikator der Wertung nicht.
- **Drag:** an Sprüngen und endenden Spuren kommt es zum Totalschaden.

## Was fehlt

- **Prolog (Event 0).** Das Original zeigt bei GO UNDERGROUND `MU_UG_Explained` und fährt den Prolog (Filme `01_DAY`, `02_FAN`, Rundkurs 1003, 2 Runden). Die Engine nimmt den Überspring-Pfad, den das Original nur mit einem Entwicklerschalter geht ([0x735e74]). Der Autopilot kann ihn deshalb nicht spielen.
- **Rangliste nach dem Finale** (`MU_UG_RankScreen.fng`) gibt es nicht.
- Den Abspann startet das Original nach dem Finale nicht von selbst; der Autopilot öffnet ihn wie ein Spieler über OPTIONS, CREDITS.
