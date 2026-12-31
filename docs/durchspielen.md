# Durchspielen mit dem Autopiloten

Der Autopilot spielt das Spiel vom Programmstart an mit denselben Eingaben wie ein Spieler: Menütasten und Zeichen in den Menüs, im Rennen Lenken, Gas, Bremse, Handbremse, Schalten, Nitro und "Zurücksetzen" als Gamepad. Er liest den Bildschirm und den Spielzustand nur, um die nächste Eingabe zu wählen. Er setzt keinen Zustand, überspringt kein Event und wertet nichts um (Karte 3542, Playbook Abschnitt 30).

## Aufruf

```
uv run --no-project python -I tools/build.py
uv run --no-project python -I tools/autopilot.py                      # voller Lauf mit frischem Profil
uv run --no-project python -I tools/autopilot.py --to 8               # bis Event 8 gewonnen ist
uv run --no-project python -I tools/autopilot.py --from 23 --to 30    # ab Event 23 mit dem Schnappschuss des letzten Laufs
uv run --no-project python -I tools/autopilot.py --record <ordner> --to 7  # als Video (siehe unten)
```

Das Skript reicht `--from` und `--to` als Schalter an die Engine weiter: `nfsu.exe -autopilot -profiles <ordner> -autopilot-from 23 -autopilot-to 30` (auch im Launcher unter Developer, "Autopilot from event"). `-autopilot-from n` legt den Schnappschuss `<ordner>/snapshots/before-n.txt` als Profil "Autopilot" an und bricht ohne ihn mit Fehler ab, `-autopilot-to n` hört nach Event n auf. Beide brauchen `-autopilot`.

Unsichtbar, ohne Fokus und Ton, im Zeitraffer (`-turbo`). Log und Profil liegen in `.local/autopilot/`. Exit 0 heißt: Ziel erreicht ohne Hilfe (mit `--overcar 3,2.2` nur das Über-Auto). 1: Prüfung nicht bestanden, 2: Hänger oder ein Event nach acht Versuchen nicht gewonnen, 124: äußeres Zeitlimit. Zum Zusehen `nfsu.exe -data <spiel> -showcase` (`-showcase-window x,y,b,h`, `-showcase-speed`, `-showcase-sound`). Am Ende steht 10 s "fertig, Hilfen: n" (oder wo er abgebrochen hat), dann beendet sich das Programm; `-showcase-hold` lässt das Fenster offen.

## Anspielen und Hintergrundfenster (Karte 3751)

`tools/try.py` startet frisch Gebautes an der Stelle, um die es geht: `uv run --no-project python -I tools/try.py sprung` (mit echter Maus und Tastatur), `--shot` unsichtbar mit einem Bild unter `.local/shots` (`--card <Nr>` legt es zusätzlich nach `~/.claude/screenshots/re-nfsu/<Nr>/`), `alle` nimmt jede Stelle der Reihe nach, `zuschauen [--from n] [--to m] [--speed s]` lässt den Autopiloten als Kachel fahren (mit einer Kopie der Schnappschüsse, die Profile von `tools/autopilot.py` bleiben unberührt). Die Stellen stehen in `tools/try.txt` (`name|Beschreibung|Schalter von nfsu.exe`), zu jedem neuen Merkmal kommt eine Zeile dazu.

Fenster von Hintergrund- und Testläufen liegen außerhalb des Bildschirms und nehmen nie den Fokus. Ein Klick auf das Symbol in der Taskleiste (Aktivierung, Verkleinern oder Wiederherstellen) holt das Fenster ohne Fokus mittig auf den Hauptbildschirm (`Window::reveal`, Playbook Abschnitt 18), das X schickt es wieder hinaus und der Lauf geht weiter. Von selbst kommt es nie hervor. Belegt am Lauf `-mode race` im Hintergrundmodus: vorher -32000,-32000, nach der Wiederherstellen-Nachricht 1397,632 ohne Vordergrund, nach WM_CLOSE wieder außerhalb und der Prozess läuft.

## Als Video (Karte 3889)

`-showcase-record <datei.mp4>` fährt denselben Lauf unsichtbar in 1x und nimmt ihn in 1920x1080 mit 60 Bildern je Sekunde und Ton auf. Das Bild kommt aus dem Bildpuffer (kein Present, kein VSync), der Ton aus dem eigenen Mischer ohne Tongerät (`app/recorder`), je Simulationsschritt ein Bild und 735 Proben je Kanal: Die Aufnahme hängt nicht davon ab, wie schnell der Rechner ist. `ffmpeg` muss im PATH liegen. Pipe, Zwischendateien und Zusammenfügen übernimmt `re::VideoRecorder` aus anvil (`re/video_recorder.h`, Karte 3929): H.264 mit `-crf 18 -preset slow` in BT.709, AAC mit 192 kbit/s bei 48 kHz; neben dem Video liegen während der Aufnahme `.video.mkv`, `.audio.s16le` und `.ffmpeg.log`, nach Erfolg sind sie weg. `tools/autopilot.py --record <ordner>` legt neben das Video eine `.txt` mit Commit, Dauer, Endpunkt und Hilfen. Das Bild ist echtes Full HD: Rennen und die Szene hinter den Menüs füllen 16:9. Die Oberfläche (FEng, HUD) bleibt 4:3 und steht in 1440x1080 mittig (die Ganzzahl-Skalierung ist dafür aus), Filme bleiben 4:3. Oben rechts stehen Rennzähler, Hilfen und der aktuelle Schritt des Autopiloten. Zum Zuschauen drückt er in den Menüs viermal langsamer und sieht sich die Filme der Karriere an, nur die Intro-Filme überspringt er. EA Trax ist lizenzierte Musik, deshalb nimmt das Skript mit `-showcase-nomusic` auf: no EA Trax, and the films are silent because their one sound track carries music. Effects, engines and menu speech stay. Fehlt Direct3D das Gerät (Bildschirm gesperrt, Fernsitzung weg), stehen Spiel und Aufnahme, bis es wieder da ist. Gehen trotzdem mehr als 60 Bilder verloren, endet der Lauf mit Fehler.

## Ablauf

1. Intro mit Enter überspringen, Profil "Autopilot" mit Namenseingabe anlegen, Hauptmenü, GO UNDERGROUND, Willkommenstext, Prolog (Event 0), erstes Auto wählen.
2. Vor jedem Event fehlende freie Leistungsteile über CUSTOMIZE, PERFORMANCE kaufen.
3. Verlangt ein offenes Turnier Rufsterne (ab Event 14), Optikteile über CUSTOMIZE, VISUAL kaufen: Karosserie, Zubehör und Felgen, jeweils das Teil mit den meisten Punkten je Dollar, mit der Rückfrage vor dem Kauf. Lack, Vinyls und Aufkleber kauft er nicht.
4. Karte, Briefing (MEDIUM), Rennen, Seiten nach dem Rennen. Verloren: Neustart über die Knöpfe nach dem Rennen, jedes Mal mit anderer Fahrweise, höchstens acht Versuche. In a tournament he drives a lost race again before he goes on to the next one. After two lost road races with the same parts he goes back to the garage and drives one performance class lower (see "Wie er fährt").
5. Nach jedem Event abmelden, Profil neu laden, Stand vergleichen, Schnappschuss für `--from` (`-autopilot-from`) ablegen.
6. Nach dem Finale den Glückwunsch bestätigen, OPTIONS, CREDITS bis zur letzten Zeile.

The car (NFS-6483): he chooses the GOLF as the first car. Before a drag event he trades it for the MIATA over CUSTOMIZE, TRADE IN, and back before the next other race. If the bank cannot pay the difference, he drives with the car he has. Each event gets one trade at most.

Unbeaufsichtigte Läufe ohne Bild (`-autopilot` ohne Zusehen, ohne `-showcase-record`, ohne `-shot`) laufen auch, wenn Direct3D 9 kein Gerät der Grafikkarte hergibt (Bildschirm gesperrt, `D3DERR_NOTAVAILABLE`): Dann nimmt `Device` ein NULLREF-Gerät, das alle Aufrufe annimmt und nichts rastert (Karte 3741; WARP gibt es für Direct3D 9 nicht, `d3d10warp.dll` hat kein `D3D9GetSWInfo`). Ergebnis und Spielstand bleiben gleich: Teillauf ab Event 3 mit `NFSU_SOFTWARE_DEVICE=1` (erzwingt den Rückfall zum Prüfen) gewinnt Event 3 mit Bargeld 3500 wie mit Grafikkarte, in 12 s. Tests, Spieler und alles mit Bild bekommen weiter `NoDeviceError`.

Hänger erkennt er selbst (Menü 90 s ohne Änderung, Rennen 120 s ohne Fortschritt: Neustart über die Pause, 900 s Rennzeit) und schreibt Bildschirm oder Event und den Zustand ins Log.

## Module

| Datei | Aufgabe |
|---|---|
| `engine/autopilot/autopilot` | Ablauf, Zählung, Hänger, Ergebniszeile |
| `engine/autopilot/menu_pilot` | Menütasten und Einkauf |
| `engine/autopilot/car_setup` | which parts to take off so that the car is one performance class lower |
| `engine/autopilot/race_pilot` | Rennen: wählt den Fahrer, holt im Drift ein festgefahrenes Auto heraus |
| `engine/autopilot/road_planner` | Rundkurs, Sprint, Knockout, Zeitfahrt: fahrbare Linie mit Probefahrten |
| `engine/autopilot/drag_planner` | Drag: Probefahrten mit der Spurwahl des Spiels |
| `engine/autopilot/drift_search` | Drift, first attempt: a beam search over chains of inputs, with copies of the car and of the scoring |
| `engine/autopilot/drift_planner` | Drift, further attempts: probe runs with one input each, then back to the line |
| `engine/autopilot/drift_driver` | Drift: what both drivers share, following the line and the frame for the scoring |
| `engine/autopilot/parallel` | verteilt die Probefahrten auf höchstens zwölf Kerne |
| `app/autopilot_glue` | tippt die Tasten ins Fenster, reicht das Gamepad ins Rennen |

### Wie er fährt

Alle Fahrer arbeiten gleich: Sie kopieren das eigene Auto, fahren mit der echten Fahrphysik und den Wänden ein paar Sekunden voraus, vergleichen die Wahlen und drücken die Tasten der besten. Verkehr und Gegner denken sie mit gleichem Tempo weiter. Im Drag läuft dazu eine Kopie der Spurwahl mit (`DragRace::with_player`), im Drift eine Kopie der Wertung (`RaceSimulation::drift_clock`). Die Kopien ändern am Rennen nichts. Ein Mensch kann so nicht rechnen: Der Autopilot belegt, dass es mit den Tasten eines Spielers eine Fahrt zum Sieg gibt, nicht, wie schwer sie ist.

Zwei Befunde, die den Fahrer ausmachen:

- Wandberührungen darf die Probefahrt nicht extra bestrafen, das verlorene Tempo steckt schon in der Physik. Mit Strafe war er auf den Zeitfahrten bis zu 15 s langsamer.
- Der Drift-Fahrer blickt nach der gehaltenen ersten Eingabe 1,2 s zurück zur Linie voraus (`kFollowSteps` 72). Mit 0,6 s fuhr er sich auf 1306 fest (Event 86: Platz 2 bis 4 in acht Versuchen, 17 Zurücksetzer). Mit 1,2 s gewinnt er 13, 44, 65 und 86 im ersten oder zweiten Versuch (Messfahrten `NFSU_PILOT_EVENT`, vorher brauchten 13 und 44 drei Versuche). Since the original steering (NFS-6303) and the steering aid 0x42a860 in drift (NFS-6328) the driver judges its probe runs with the game's drift scoring first and tolerates 8 m beside the racing line (`kLineRoom`, before 3 m: event 3 was lost in all eight attempts). With that it wins 3, 13, 44, 65 and 86 on the first attempt (NFS-6391). With the road noise, the reset state and the collision stamp (NFS-6380) event 86 is lost by the first six ways of driving; the seventh (33 m/s, own judging) wins it.
- The drift tracks 1306 and 1308 cross over themselves, and the route is flat. The drift driver used to look for his place on the whole route and under the bridge took the road above for his own: he turned into the wall and drove back, on 1308 with up to 189 resets. Now every probe run goes on from the place the race knows (`RacerStatus::sample`, `RouteCursor`), and the driver who frees a stuck car gets his line at the start, not from the place where the car is stuck. After that the order of the ways of driving was measured again: 36 m/s with the own judging comes first, it wins all 18 drift events on the first attempt without a reset and with more points than the way that was first before (NFS-6950, measured on a Mac with `NFSU_PILOT_EVENT`).
- Since NFS-6482 the first attempt of a drift event is a search: every 0.2 s it strings together nine pieces of input of 0.2 s, keeps the 13 best chains after each piece and drives the first piece of the best one. Places among the 13 are shared out by first piece and by multiplier, otherwise the long drift that raises the multiplier is dropped before it pays. The weights come from a search over events 50 and 56. Measured with the GOLF without the over-car on MEDIUM (`NFSU_PILOT_CAR=1,1`): it wins all 19 drift events on the first attempt, with 1.3 to 4.5 times the points of the best rival. The driver before it, which stays for the further attempts, wins 17 of 19 and loses 90 (0.87) and 109 (0.97) in all seven ways of driving. The search uses the walls more, computes about ten times as much and goes on from the place the race knows like the driver before (`RouteCursor`, NFS-6950). Test `drift_pilot_stock_car`.
- A reset can put the car onto a node right in front of a reset zone and facing it (1004 in reverse at (1615, 229)). Every way forward then ends in the zone, all plans have the same value, and the driver used to take full throttle into it again and again until the time limit (event 92). When all plans are lost he now also tries to back off, for 0.8 s and for 1.6 s, because a car that still rolls has to stop first. The probe runs know that zones leave a car alone for 2 s after a reset (`Race::reset_hold`). The same number tells him about every reset, also one of a few metres, and ground given up by backing off does not count as standing still: before, he pressed "reset" while he was already driving away (NFS-6971, test `road_planner_leaves_reset_node_1004`).
- The drag driver first picks the lane and the brake, then for that lane the throttle (100, 80, 60 %), the shift point (300 rpm before it to 50 after it) and whether to use nitrous. Before, shift point and nitrous were fixed and each retry had its throttle. Measured in the MIATA without the over-car on MEDIUM, up to five attempts per race, seeds 0 and 5: it wins 46 of 46 drag events with 3 lost races, the driver before 44 of 46 with 18 lost races, and from event 42 on it is mostly 2 to 3 s faster. A lane change has to gain 1.5 m, otherwise the car weaves and loses speed. Retries look ahead for another time (2 to 5 s). Drag event 4 is won on the first attempt by both drivers since the opponents keep to the pedal limit of the event (NFS-7666, NFS-6481, test `drag_pilot_stock_car`).
- The road driver improves a whole way (NFS-6534). Every 0.2 s he first compares single choices (another place beside the line, another pace, held for 0.8 s) like before. The best one, the line itself and the way of the last decision then start a small search: a way has six pieces of 0.4 s, each with a place and a pace, and three rounds of 24 ways change one to three pieces at random. Every way is driven over the same 3.5 s, and the best one stays for the next decision. The random numbers come from a fixed seed, so a race stays the same. The search was needed because the opponents drive at the pace of the original since NFS-6975: the driver before it, without the over-car, won the prologue on the fifth attempt and lost event 1 at first (160 s, 4.7 s behind the winner); now it takes 148 s and wins. A beam search like the one for drift was tried first and was slower than the old driver in time trials, because it judges a way before it has seen the next corner.
- Fewer parts can win a race (NFS-6534). The opponents get cars about as strong as the player's, but the speed they aim at is that of the racing line for the player's performance class (limits 280, 390 and 500 points). The files of the track give for one lap of 1006 in reverse 64.0, 59.9, 56.6 and 52.0 s for the classes 3 to 0. The GOLF of event 35 has 287 points: just in class 2, so the opponents drive 4 s faster per lap than against a car with 7 points less. On top they have the simple physics (`module-dynamics.md`, MellowMover) and take corners at 190 to 220 km/h where the full physics of the player allows about 150. So after two lost races he takes parts off until the car is at the top of the class below, and does it again after two more. The next event gets all parts back. Measured with `NFSU_PILOT_CLASSES_LOWER=2` on the first attempt (35 has only one class to go): events 35, 53 and 59 are won by 121, 262 and 484 m, with all parts they are lost by 11.4, 4.3 and 2.8 s, and event 35 was lost in all eight attempts of a run. Ten other cars, a longer look ahead, more weight on the speed at its end and the racing line of the track files as a base did not win event 35 or 53.
- Das Linientempo wird am Serienauto gemessen: Mit dem Griff des Über-Autos dreht sich das Messauto schon bei wenig Lenkung.

## Hilfen

None since NFS-6534: he drives the cars the career sells him, with the parts he can pay, and the result line says `Hilfen: 0 (keine)`. Retry, restart and "reset" are functions of the game; the result line counts them too.

The over-car, the help of all runs before, is an option now: `-overcar 3,2.2` (engine torque x3, grip x2.2, factors 1 to 3, only the player's car; in the launcher under Workshop "Over-car", `tools/autopilot.py --overcar 3,2.2`). It is counted as a help. The smaller grip it had in drift events (1.6, NFS-4010) is gone: with the drift search it wins all 19 of them on the first attempt with 2.2 too (measured 31.12.2026 with `NFSU_PILOT_CAR=3,2.2`).

What the engine does for the over-car: Damit der zusätzliche Griff das Auto nicht auf zwei Räder wirft, greifen die Reifenkräfte entsprechend höher an (Hebelarm nach unten durch 2,2); es rollt in der Kurve wie das Serienauto, rund 2 Grad statt bis zu 66. Das Spielerauto ohne Schalter bleibt unverändert (Testfall `vehicle_corner_roll`). Außerdem richtet es sich nach einem Wandstoß und in Sprüngen selbst auf (`level_boosted`, keine Funktion des Originals, Testfall `vehicle_ramp_roll`): Vorher stand es nach Sprüngen bis 85 Grad schräg, jetzt bleibt es in den Events 1 bis 17 unter 45 Grad. `tools/roll_spots.py` listet nach einem Lauf jede Stelle darüber mit Event und Videozeit. Vor der Baustellenrampe in L1RA (Strecke 1006 rückwärts) hält der Fahrer höchstens 162 km/h: Schneller flöge das Auto durch ein Gebäude, das keine Kollision hat. Auch vor der Kuppe mit den Brückenträgern (höchstens 187 km/h) und vor der Rampe auf 1102 rückwärts (151 km/h) geht er vom Gas: Dort flog nur das Über-Auto, und die Verfolgerkamera zog mit ihm durch Träger und Rohre (Testfall `autopilot_construction_ramp`). Jede Aufnahme der Sprungkamera steht ebenso im Log (`Sprungkamera: Event, Video, Dauer`), damit man sie im Video ansehen kann.

## Stand

**31.12.2026 (NFS-6534):** The first run from a fresh profile without the over-car, on Windows, `tools/autopilot.py`, MEDIUM, 2:21 hours real time beside other load: **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0), `Hilfen: 0 (keine)`.** 36 lost, 32 repeated, 171 stages, 6 resets. Events 35, 39, 53, 59, 60 and 87 were won with fewer parts (see "Wie er fährt"), 53 on the fifth attempt and two classes lower. The tournament 6 took six attempts, 48 five. Two runs before it stopped at events 6 and 35.

**31.12.2026 (NFS-6482):** Run from the start on Windows with the drift search (see "Wie er fährt"), `tools/autopilot.py`, MEDIUM, over-car, 64 minutes real time beside a full test run, builds and other load: **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 0 lost, 0 repeated, every event on the first attempt, 139 stages, 0 resets, one help (the over-car).

**31.12.2026 (NFS-6481):** Run from the start on Windows with the new drag driver (see "Wie er fährt"), `tools/autopilot.py`, MEDIUM, over-car, 58 minutes real time beside a full test run and builds: **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 0 lost, 0 repeated, every event on the first attempt, 139 stages, 1 reset, one help (the over-car).

**30.12.2026 (NFS-7663):** Run from the start with a fresh profile and the car body on the road (`module-dynamics/contacts.md`, "The body on the road"), `tools/autopilot.py` on a Mac, MEDIUM, over-car, 13 minutes real time beside a full test run: **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 1 lost (drag event 106), 1 repeated, 140 stages, 1 reset, one help (the over-car).

**29.12.2026 (NFS-6950):** Run from the start with a fresh profile (`tools/autopilot.py` on a Mac, MEDIUM, over-car, 20 minutes real time beside a full test run): **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 1 lost (drag event 62), 1 repeated, 140 stages, 2 resets, one help (the over-car). All 18 drift events on the first attempt. Not run on Windows.

**29.12.2026 (NFS-6483):** Run from the start on Windows with the car chosen per race (MIATA for drag, GOLF else), MEDIUM, over-car, 54 minutes real time beside other load: **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 40 trades, every drag event on the first attempt, 7 lost, 7 repeated, 146 stages, 8 resets. Drift event 90 took two attempts and 109 seven of the eight allowed.

**29.12.2026 (NFS-6448):** The same on Windows, on the city with street props and before the car is chosen per race (NFS-6483), MEDIUM, over-car, 57 minutes real time beside the full test run: **all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 7 lost, 11 repeated, 146 stages, 68 resets, one help (the over-car).

**27.12.2026 (NFS-6448):** Run from the start after the opponents got the simple physics of the original (`module-dynamics.md`, MellowMover), on a Mac, MEDIUM, over-car, 10:09 minutes real time beside other load: **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 6 lost, 14 repeated, 145 stages, 152 resets, one help (the over-car), so the same as the run below. The drift events 33, 38, 65 and 73, measured with `pilot_event`, are the same to the point as before, because the player drives them without other cars on the track.

**27.12.2026 (NFS-5779):** Run from the start with the unique parts of TJ and Samantha (`frontend/reward-screens.md`): **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** The autopilot takes the first part on each of the eight reward screens. 6 lost, 14 repeated, 145 stages, 151 resets, one help (the over-car), 18:29 minutes real time beside other load. More repeats than the run below: events 90, 93, 105 and 109 were lost once or twice. Probable reason, not measured: the Junkman parts come on top of the factors of the over-car, and all rivals get them too.

**27.12.2026 (NFS-6405):** Run from the start with a fresh profile on the current physics (`tools/autopilot.py` on a Mac, MEDIUM, over-car, 7:35 minutes real time): **prologue and all 112 events won, finale and credits reached, result BESTANDEN (exit 0).** 1 lost, 5 repeated, 140 stages, 70 resets, one help (the over-car). 107 events on the first attempt; the drift events 65, 86, 90, 105 and 109 took two. Not run on Windows.

The run before (NFS-6391) stopped at drag event 79. The car landed behind the crest of 1206 with more than 25 m/s, the engine took that for a fall through the world and put it back to a standstill (`RaceSimulation::fell_out`, `docs/race/rennablauf.md`). With the look at the road, event 79 is won in 23 of 24 measured races (12 seeds, first two ways of driving).

Earlier run: Lauf von vorn am 13.12.2026 mit frischem Profil (`tools/autopilot.py`, MEDIUM, Über-Auto, 54 Minuten echt): **Prolog und alle 112 Events gewonnen, Finale und Abspann erreicht, Ergebnis BESTANDEN (Exit 0).**

Ergebniszeile: 112 Events gefahren, 112 gewonnen, 3 verloren, 8 wiederholt, 143 Etappen, 92 mal zurückgesetzt, 112 mal gespeichert und neu geladen (Stand jedes Mal gleich), Finale ja, Abspann ja, Hilfen: 1 (Über-Auto Leistung x3, Griff x2.2).

104 Events im ersten Versuch. Je zwei Versuche brauchten:

| Event | Art |
|---|---|
| 58 | Knockout |
| 59 | Rundkurs |
| 79, 88 | Drag |
| 80 | Turnier |
| 86, 105, 109 | Drift |

Die sieben Zeitfahrten (Event 7, 15, 26, 47, 68, 77 und 97) gelangen alle im ersten Versuch. Die Zeitlimits, Gegner und Regeln sind unverändert. Seit das Über-Auto nicht mehr auf zwei Räder kippt (#3991), sind es deutlich weniger Fehlversuche als im Lauf vom 12.12. (9 verloren, 19 wiederholt, 257 mal zurückgesetzt).

Verlauf: Am 07.12. gewann ein Lauf von vorn 72 Events (bis zur vorgegebenen Grenze). Am 09.12. kam der erste Gesamtlauf bis Event 84 und brach im Drift 86 (1306) ab, weil die Probefahrt des Drift-Fahrers nur 0,6 s zurück zur Linie schaute und er sich auf dieser Strecke festfuhr (Karte 3816); mit 1,2 s (`kFollowSteps`) gewann der zweite Lauf alles. Beleg: Log `run-20261209-171832.log` aus `.local/autopilot/`.

Lauf auf **schwer** am 09.12.2026 (`tools/autopilot.py --difficulty 2`, Über-Auto, 25 Minuten): Events 1 bis 46 gewonnen, darunter die Zeitfahrten 7 (Limit 95 s, im zweiten Versuch mit 94,0 s), 15 (152 s, zweiter Versuch, 149,7 s) und 26 (144 s, erster Versuch, 133,8 s), dann Abbruch an der **Zeitfahrt 47** (Strecke 1103 rückwärts, Limit schwer 120 s): acht Versuche mit 121,8 bis 136,9 s, die beste 1,8 s über dem Limit. Auf mittel (Limit 128 s) gewinnt er sie mit 125,0 s. Das sagt nur, dass das Limit auf schwer für den Autopiloten knapp ist; ob es ein Mensch oder das Original schafft, bleibt offen (Karte 3474, braucht die Messung im Original unter Windows XP). Bis dahin: Mehr als mittel ist nicht belegt. **Update 27.12.2026 (NFS-3474):** with the current physics and steering, `pilot_event` wins all seven time trials on hard even with the stock car (47 on the second way of driving, 117.0 s against 120 s); numbers in `race/zeitfahrten.md`.

### Offen

- **Respots:** 92 mal "Zurücksetzen" in 143 Etappen. Das ist eine Funktion des Spiels, aber kein sauberes Fahren.
- Ob ein Mensch die Zeitlimits mit unserer Physik schafft, belegt der Autopilot nicht: Er rechnet mit Kopien seines Autos voraus (Abschnitt "Wie er fährt"). Time trials: see `race/zeitfahrten.md`.

## Messfahrten

`tests/test_pilot_event.cpp` fährt einzelne Karriere-Events mit demselben Fahrer ohne Grafik und Menüs, mit Zeitschritt und Zufallswert wie das Spiel mit `-turbo`:

```
NFSU_PILOT_EVENT=7,15 NFSU_PILOT_ATTEMPTS=4 .local/bin/nfsu_test.exe <spiel> pilot_event
```

The player's car is the GOLF, the one the autopilot buys in a run from the start (`NFSU_PILOT_MODEL` takes another one; before NFS-6405 the test drove the MIATA and so said nothing about the full run). `NFSU_PILOT_CLASSES_LOWER=1` takes parts off until the car is one performance class lower. `NFSU_PILOT_SEED=5` changes the start grid and the traffic, `NFSU_PILOT_FIRST=2` starts with the third way of driving: together they show whether a win is safe or luck. `NFSU_PILOT_CAR=3,2.2` wählt das Über-Auto (without it the car is as the game has it, like in a full run), `NFSU_PILOT_TRACE=1` schreibt jede Sekunde Ort und Tempo. A drag line also names the fastest opponent at the finish so far (`rival`, 0 when nobody was there yet) and the state of the car (`status`, 6 blown engine, 7 totaled). Das ist ein Messwerkzeug und kein Nachweis: Die Events davor gelten als gewonnen, Leistungsteile sind ohne Menü gekauft, und die Rufsterne werden nicht geprüft. Die Zeitlupe der Sprungkamera gibt es nur im Spiel, einzelne Zeiten weichen deshalb ab. Events are given by their internal id: 1 to 84 are the races of the same number, 86 to 113 are races 85 to 112 ([guide](guide/README.md)), id 85 does not exist. A run is given up after 1200 simulated seconds; with the former 420 s the stock car was cut off in the 6 lap road race 96 (it needs 440 s) and counted as lost (NFS-6533).

## Was fehlt

- **Prolog (Event 0).** Läuft wie im Original: `MU_UG_Explained`, Film `01_DAY`, Rundkurs 1003 mit zwei Runden im vorgegebenen Auto, Film `02_FAN_S`, Autowahl (`frontend/karriere-bildschirme.md`, Prolog und erstes Auto). Der Autopilot fährt ihn wie jedes Event und nimmt den GOLF.
- Die Rangliste nach dem Finale gibt es (`frontend/karriere-bildschirme.md` "Rangliste"), MAGAZINES im Knotenpunkt auch.
- Den Abspann startet das Original nach dem Finale nicht von selbst; der Autopilot öffnet ihn wie ein Spieler über OPTIONS, CREDITS.
