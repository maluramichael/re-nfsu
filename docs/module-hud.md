# Modul hud: Rennanzeige

Paket "hud" (zweite Runde). Die Rennanzeige ist das Original-Paket `HUD_SingleRace.fng` aus `Global/INGAMEB.BUN` mit Originaltexturen und Originalschriften. Darüber liegt die Logik der HUD-Widgets aus Speed.exe 1.4, Funktion für Funktion nach dem Ghidra-Dekompilat (Caliko06-Klon `census/ghidra/decomp_*.c`), mit Disassembly (capstone) dort, wo Ghidra Argumente verlor. Konstanten stammen aus dem Abbild der eigenen Installation (Datei-Offset = Adresse - 0x400000). Caliko06s eigene Änderungen (`host/*.c`, Remaster, `RN_MAP`-Varianten aus `docs/re_minimap.md`) sind nicht übernommen.

Belegbilder (1024 x 768, `nfsu_test` mit `NFSU_HUD_SHOT`), im Bilderordner (nicht im Repo):

| Bild | Inhalt |
|---|---|
| `runde2-hud-countdown3.png`, `-countdown2.png`, `-countdown_go.png` | Countdown 3, 2, GO (Farbe, Alpha, Größe nach 0x4a8000), Nadel im Leerlauf, Gang N |
| `runde2-hud-drive1..4.png` | Fahrt auf 1001: Nadel, Tempo, Gang, Platz 4..1, Rundenzeit, Nitroring, Schaltlicht, Karte dreht mit |
| `runde2-hud-motion.png` | Streifen aus drive1..4: Karte und Drehzahlmesser in Bewegung |
| `runde2-hud-wrongway.png` | WRONG WAY (FadeIn, dann Blink), Runde 2/2, Bestzeit |
| `runde2-hud-raceover.png` | Rennende: nur noch "Race Over" mit Balken (Skript Animate) |

Der Hintergrund der Bilder ist eine Füllfarbe; im Rennen liegt die Anzeige über der Szene.

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/hud/hud_state.h` | `HudState`: alles, was die Widgets je Bild lesen, mit Herkunft im Original |
| `engine/hud/hud_formulas.h/.cpp` | Reine Rechnungen: Nadelwinkel, Zifferblatt, Gang, Tempo, Schaltlicht, Zeitformat, Countdown, Sinusreihe |
| `engine/hud/hud_screen.h/.cpp` | `HudScreen`: `frontend::PackagePlayer` plus Farbe, Drehung, Größe, die der HUD-Code in den Datenblock schreibt |
| `engine/hud/hud_renderer.h/.cpp` | Zeichnet ein `HudScreen` (Regeln wie `frontend::FengRenderer`, aber mit Überschreibungen) |
| `engine/hud/hud_model.h/.cpp` | `HudModel`: HudManager mit Widgets und Sichtbarkeitsmaske, ohne D3D |
| `engine/hud/hud_race_info.cpp` | Split time, leaderboard with its views, drift milestones (part of `HudModel`) |
| `engine/game/lap_time_table.h/.cpp` | Time along the racing line, for the gaps between racers |
| `engine/hud/track_map.h/.cpp` | Minimap: Modustabelle, Kartenrahmen, Projektion, Beschneidung, Symbole, Zeichnen |
| `engine/hud/hud.h/.cpp` | `Hud`: lädt alles und zeichnet |
| `tests/test_race_info.cpp` | Split time, leaderboard, nitrous colours, milestones, time table |
| `tests/test_hud.cpp` | Formeln gegen Werte aus Dekompilat und Abbild, Sprachtexte, Widgets, Karte, Bilder |

`engine/frontend` ist unverändert und wird mitgenutzt (Paketleser, Abspieler, Schriften, Sprachtexte).

## Zeiten

Zeiten im `HudState` sind Ticks zu 1/4000 s wie im Spiel (0x6cca38 = 0.00025).

## Exakt wie im Original

### Ablauf und Sichtbarkeit

- Paket: Der Spielerkonstruktor 0x42b0d0 baut `HudManager` 0x4a8e40 mit `HUD_SingleRace.fng` (Zeichenkette 0x6ca92c). Es liegt in `Global/INGAMEB.BUN` (21 Pakete, darunter auch `HUD_Drift.fng`, `drag_HUD_test.fng`, `2PHudTop/Bot.fng`).
- HudManager 0x4a8e40: ohne Drag erst alle Objekte unsichtbar (`FEngSetAllObjectsInPackageVisibility` 0x4f6a10, besucht rekursiv auch Gruppen), dann die Widgets, zum Schluss `SetFlags(0xffffffff, 0)` und `SetFlags(0, 0)`.
- Widgets registrieren ihre Objekte beim Bau über FEng::HashName (0x4fd230). Namen aus dem Disassembly der Konstruktoren (Ghidra verliert die Register-Argumente): HudTach 0x4a03d0 (`3rdPersonNeedle` +0x30, `3rdPersonTach` +0x68, `rpm_fill` +0x6c, `3rdPersonSpeed` +0x70, `3rdPersonSpeedUnits` +0x74, `3rdPersonGear` +0x7c, `Redline` +0x94, `Shift_light` +0x90, `RPM_1..10`, ...), HudTurbo 0x4a1290, HudPosition 0x4a00c0, HudNos 0x4a5ca0, HudLapCounter 0x4a1580, HudWrongWay 0x4a3ba0, HudRaceOver 0x4a7c90, HudTimedMessage 0x4a7f90 (Objekt-Hash 0x2da220aa = `321_Go`).
- Masken der Widgets (Konstruktoren, Feld +0x10/+0x14): Tacho und Turbo 0x10000060, Platz 0x200, Runden 0x508, Falschfahrt 0x4000, Rennende 4, Karte 1, Zwischenzeit 0x80, Rangliste 0x800000, Stilpunkte 0x20000, Nitro hi 0x40000, Countdown hi 0x20000.
- HudManager::SetFlags 0x4a9540: Maske lo & 0xfdfbffff, ein Widget wird nur umgeschaltet, wenn sich sein Bit ändert; HudWidget::SetVisible 0x49fec0 zeigt bei Gruppen auch die Kinder. HudManager::Update 0x4a9440 ruft die Updates, jedes läuft nur, wenn das Widget aktiv ist.
- Player::ComputeHudFlags 0x42e620, Fall Einzelrennen (Player +0x20 == 0): lo 0x140000, Karte 1 wenn der Kartenmodus nicht 6 ist, Runden 0x508, Zwischenzeit 0x80, Platz 0x200 (weg, wenn nur ein Fahrer), Tacho 0x40 mit hi 0x40000, zuletzt 0x4000; hi 0x20000 bei 0x700e8c == 0. Nach dem Ziel (Player +0x58, Zustand 4): 0x40004.

### Drehzahlmesser, Tacho, Gang (HudTach::Update 0x4a0f50)

- Nadel: CalcAngleForRPM 0x4a0ea0. Anteil = clamp(rpm / max_rpm, 0, 1) (Motor +8), Bereich 44..215 Grad (0x6cc950, 0x6cc80c), ab max_rpm 9000 (0x6cc940) 50..210, ab 10000 (0x6cc94c) 45..225, Faltung über 360. Getestet: 4000/8000 -> 129.5 Grad.
- Drehung: FEngSetRotationZ 0x4f6a70. Grad * pi/180 (0x6cca50) * 10430.378 (0x6cca4c) als Angle16, Matrix [[c, s], [-s, c]] (Zeilenvektor) mit c = sin(a + 0x4000). Die Nadel dreht um ihre Mitte: ihr Mittelpunkt (82.4, -27.6) in GaugeCluster liegt auf der Nabe des Zifferblatts (Textur 256 x 128, Nabe bei etwa (68, 70)), die Nadeltextur hat ihren Drehpunkt in der Mitte.
- Sinus: Angle16_Sin 0x564b10 als Taylorreihe bis x^9 nach Faltung (0x6cc980, 0x6cca40..0x6cca90, Koeffizienten 0x6cca80..0x6cca8c), nachgebaut.
- Zifferblatt: HudTach_PickFaceHashes 0x432a30 wählt `3RDPERSON_<n>LINES` (Skala) und `<n>RED` (roter Bereich) aus `Global/DYNTEX.BIN` nach max_rpm (9500, 8500, 7500) und Rot (9000, 8000, 7000, 6500), bStringHash. Fehlt die Skala, blendet das Spiel 3rdPersonTach und Redline jedes Bild aus (+0x98).
- Tempo: `"%3d"` von ftol(|v| * 3.6) (0x6ccadc) bzw. * 2.237 (0x6cc9f0). `_ftol_nocw` 0x674898 schneidet ab (fistp mit Korrektur). Einheit: Sprachtext 0x8569a25f "KM/H" bzw. 0x8569ab44 "MPH".
- Gang: Tabelle 0x6fb7b0 (Spielgang -1 'A', 0 'R', 1 'N', 2..8 '1'..'7', sonst 'X'), `"%c"`, Farbe 0xff0080c0 bei car+0x3e8 != 0, sonst 0xffff8040.
- Schaltlicht: sichtbar, wenn rpm > Schaltdrehzahl - 0.95 (0x6fff58) * Tabelle 0x6fff60[Klasse * 9 + Spielgang] (`drag::shift_window`) und Spieler +0x23 ist 1 oder 3.
- Turbo: TurboMeter::CalcNeedleAngle 0x4a1460 mit 30..219 Grad.

### Platz, Runden, Zeiten

- HudPosition::Update 0x4a01a0: `"%d"` Platz, Endung über Sprachtext (Platz 10 -> 0xbcdd9448, sonst Tabelle 0x6ee6f8[Platz % 10], Ersatz 0xc01a6f63), `"/%d"` Fahrer. Rennzeit (falls das Objekt da ist): eingefroren, solange racer+0xd gesetzt ist, sonst nach 3 s (0x6cc7ac) Rennen +0x14.
- HudLapCounter::Update 0x4a1820: `"%2d"` Runde + 1, `"/%2d"` Rundenziel (bei offener Route aus, Runde bis 98). Without the total (open route without a time limit, free run) the word `LapText` moves: its left edge goes to the left edge of `LapNumber` plus the width of the number plus 10 (0x4a1893..0x4a18e5, 0x6cca94, set by 0x496010), its height stays. Circuits and time trials leave it where the package has it. Aktuelle Runde: ohne Startzeit Label 0x61c9b7a2 ("--:--.--"), im Ziel 3 s die letzte Rundenzeit, sonst Uhr - Rundenbeginn. In a time trial the time left instead, negative after the limit (0x4a1932..0x4a19ac, [race/zeitfahrten.md](race/zeitfahrten.md)). Best lap: the time with flag 4 (zeros). Setting up a racer (0x4333c0) stores 0x7fffffff as best lap (racer+0x60), which the formatter writes as `0:00.00`, so an empty best lap shows zeros. The dashes of 0x4a1abd need a best lap of exactly 0, which no race has.
- Times: FormatRaceTime 0x586580 with Time_TicksToClockParts 0x5864f0 and BuildTimeString 0x586090, ours is `format_race_time` in `engine/core/race_time.*`. Flag 1 is minus (set by itself for negative times), 2 plus, 4 zeros. Hundredths are cut off, a leading zero is a blank. 0 and 0x7fffffff are written as no time passed: `0:00.00` with flag 4, `0.00` without.
- Separators: 0x6ee6f0 is the number of the current language (names at 0x6ee650, written at 0x59fac5), and the jump tables of 0x586090 (0x586488, 0x5864a0, 0x5864b8, 0x5864d0) choose by it:

  | Languages | Time | From one hour |
  |---|---|---|
  | English (0), Dutch (5), Korean (7), Chinese (8) | `1:29.88` | `1h:02:05` |
  | German (2), Spanish (4), Swedish (6) | `1:29:88` | `1h:02:05` |
  | French (1), Italian (3) | `1'29"88` | `1h:02'05"` |

  The pages after a race use the same formatter: winner and best lap without a flag (0x49a2d3, 0x49a174), the gap with flag 2 (0x49a327), the finish time of the drag statistics with flag 4 (0x49d544) and its gap with flag 2 (0x49d6d9). Without a time they show the text 0x61c9b7a2.

  PC footage of an English race shows the points and the empty best lap `0:00.00`; the other languages are read in the code only.
- A sign takes the blank in front. From 10 minutes (or 10 hours) on there is none, then the text moves right by one and loses its last digit: `+12:34.5` (0x586171, 0x586291).

### Countdown (HudTimedMessage::Update 0x4a8000)

- Ziffer: Race::GetCountdownNumberToDisplay 0x434d10: 3, 2, 1 je `countdown_step` Sekunden (Rennen +0xc, 0.9 laut 0x6b79e0 in game/race.h), danach 4 = Label 0x2b9adc01 "GO", nach dem Start bis zu einem Schritt lang GO.
- Fortschritt p: TimedMessage::GetPhaseProgress 0x434dd0.
- Alpha = ftol(255 * sin16(0x4000 - ftol(p * -5898240) / 360)), also cos(90 Grad * p) (0x6ccd20, 0x6cc974); die abgebrochene Reihe ergibt bei p = 0 den Wert 255. Größe = 2 * p + 1 (0x6b6b70), bei Text ist Size der Faktor (FEImage_SetWidthScaled 0x4f7430, Fall Typ 2). Das Neusetzen der Position (0x4f7260 / 0x4f7140) ist bei Ausrichtung 5 ohne Wirkung und entfällt.

### Meldungen

- Falschfahrt (HudWrongWay::Update 0x4a3c60, offline): Zähler `WrongWay_CountDown` aus, Text Label 0x049a8afc "WRONG WAY". An: FadeIn, danach Blink (Test 0x4f6ce0 "läuft Skript X"). Aus: FadeOut, danach unsichtbar; das Bild hängt dabei wie im Original am Merker des Textes (+0x2c, 0x4a3ed2).
- Zielflagge: `HUD_SingleRace.fng` enthält keine Flaggengrafik; das Ziel zeigt das Spiel über das Rennende-Widget.
- Rennende (HudRaceOver::Update 0x4a7d60): einmal Skript "Animate" auf Meldung und Balken; Zustand 3 (ausgeschieden) Text 0xc246a543 "You were knocked out!", sonst Label 0x1f98f615 "Race Over".
- Nitro (HudNos::Update 0x4a67a0): `SR_NOS_Text` und die sechs Balken `NOS_bar_6_n` bei Nitrovorrat > 0, Stufen 4 und 2 aus. Colours: see Nitrous below.

### Split time (HudSplitTime, constructor 0x4a1b50, update 0x4a1bf0)

`SplitTimeText` appears when the player finishes a lap or reaches a new checkpoint, and goes after more than 3 s (0x6cc7ac). Red (script `ZoominRed`) means a positive value, green (`ZoominGreen`) a negative one. The option SPLIT TIME (0x4bff40, texts 0x4bfaa0) picks the reference:

| Value | Name | Shown at | Value on the screen |
|---|---|---|---|
| 0 | Race Leader (0x4a1d00) | every checkpoint | gap to the first, or to the second when the player leads (then negative) |
| 1 | Lap Record (0x4a1e20) | end of a lap | the time of the lap |
| 2 | Best Lap (0x4a1d90) | end of a lap | last lap minus best lap. A new best lap is compared with the lap before it |
| 3 | Last Lap (0x4a1e80) | end of a lap, from the second one | last lap minus the lap before |
| 4 | Off | never | the row clears bit 0x4 of Player+0x30 |

After the first lap, Best Lap shows the lap time with a minus: there is no lap before it, and the original counts that as 0 (assumption, from the field being cleared at 0x433420). A value of 0 shows nothing. If a new value comes while one is still on the screen, only the text changes. The drag package has no split time. The first value is Race Leader (0x4a9dd0).

### Gaps between racers (0x4353e0, `engine/game/lap_time_table`)

The gap is a difference of times, not of metres. When the race is set up, 0x432e80 walks along the racing line of the road network (chunk 0x34121: offset per node at +0x3c, speed at +0x6a, one line per performance class and direction; the offset counts to the right of the direction of travel, so in reverse along the node's backward axis, 0x5a7a10, 0x442330) and fills 256 slots with the time from the finish line to that part of the lap. 0x433340 looks a racer's progress up in it. A part without a node takes the speed of the part before; without any line a lap counts as 180 s (0x6ccd40). If the other racer is in the finish already, its finish time against the race clock is added. Only the display reads the table.

### Leaderboard (HudLeaderboard, constructor 0x4a1f40, update 0x4a2b10)

Four rows of `LeaderText_n` (place), `LBData_n`, `LBBacking_n` and `LBTextBacking_n`. The player's row gets the script `SetPlayerColor` on `LBBacking_n`. The view changes: 10 s main view (0x6cca94), 2 s names (0x6ccc00), 10 s main view, 2 s cars, and again.

| Race | Main view | Names | Cars |
|---|---|---|---|
| Drift | points (0x4a34c0) | 0x4a3690 | 0x4a37d0 |
| Others | gap to the player (0x4a31e0) | 0x4a2ef0 | 0x4a3020 |

Outside drift the player's own row shows the name in every view. Ahead is negative, behind positive. A racer who is knocked out or in the finish has a text instead (table 0x4a33f8: 0x5d82dba2, 0xd4293449). The car name is the text `CAR_MODEL_NAME_<car>` (0x4c2a50). The TIBURON has one per region, here always the European one (assumption). With more than four racers 0x4a3aa0 shows the leader and those next to the player. Conditions from 0x42e945: option on, no time limit, no free run, no drag.

### Nitrous (0x4a64b0)

Six bars share the capacity, `NOS_bar_6_6` empties last. A full bar has the colour from the package, the one being used gets the alpha 192 (0x6ccc04) times what is left of it, an empty one alpha 0. What is left comes from 0x449f80, so it already falls while the nitrous burns.

### Drift points (0x4a7660, 0x4a83c0, 0x4a85e0, 0x4a87b0)

`SP_Drift_Point` and `SP_Drift_Title` show the running drift and always have the same colour:

| Case | Colour | Source |
|---|---|---|
| running | yellow 0xffffff00 | 0x4a7727, when DriftManager+0x14 is 1 |
| on the bonus surface | orange 0xffff8020 | 0x4a7715, when it is not 1 |
| lost | red 0xff800000 | 0x4a88ab |

- `HudSpeedTrapDrift` writes yellow or orange into HudStylePoints+0x50 (HudManager+0x50, built at 0x4a918b) in every frame, 0x4a87b0 uses it for the item 0xa46aaea8 only. The other style messages keep the colour of the package (+0x4c, 0x4a8345).
- A drift shows only while its item is in state 0, 3 or 4 (0x436993). So the points appear when the drift counts, after 0.1 s and 50 points, not from the first moment.
- A drift lost in a contact or at the finish keeps its last number for 1 s (0x6b6b78) and hides the milestone (0x4a86a1). A new drift that counts replaces it at once. A drift that ends before it counts goes back to "ready" in the same step (0x4360d0), so nothing turns red.
- "Total" (`SP_DRIFT_TOTAL`) is written in the frame of the credit (0x4a78db). In the original a frame is one step of the scoring. Here a frame can hold several steps, so the display compares the total and the number of lost drifts with what it showed last. The points disappear in the step of the credit, the original shows them for one frame more.

### Drift milestones (0x43ef30, 0x4a7920, 0x4a7aa0)

When the running drift passes the points of items 4 to 10, `Comment_DATA` shows the name of the item for 2 s (0x6ccc00), every time, also when the item itself no longer gives style points.

Compared with recordings of the original (career races 43 to 47 and 51): the views change after 10 s and 2 s, the gaps, the green split time and "GOOD DRIFT" look the same.

### Minimap (TrackMap 0x58e540, Draw 0x58e810)

- Modus: TrackMap::SelectMode 0x42e4f0, gespeicherter Wert gegen {1, 3, 11, 5, 6} (0x6f03d4), 1 wird 3 nur bei 0x701084 == 0 (im laufenden Abbild 1): Standard ist Modus 1.
- Two players: SelectMode allows only 7 (whole track, flat, inside the placeholder) and 6 (off), in drift 8 and 6 (`0x6f03e8`, `0x6f03f0`); the map lies across the border of both views ([race/split-screen.md](race/split-screen.md)). Start and finish line are drawn in every mode but 11 (`0x58e810`).
- Modustabelle: alle 12 Zeilen aus den Immediates von TrackMap::InitModeTable 0x5912b0 (Modus 1: Kippung 0xd57a, Brennweite 200, Mitte -20 in y, Zugaben 37/75, Ausschnitt 0.564 vorn / 0.284 hinten, Symbol 0.0959, Alpha 0.2, dreht, folgt).
- Kartenrahmen: Streckenliste 0x34201 +0x8c X0, +0x90 Y0, +0x94 S, +0x98.. Winkel (1001: 731.01, -358.95, 1525). WorldToMap 0x590ad0: u = (x - X0) / S, v = (Y0 - y) / S. Textur `TRACK<id>_MAP` aus `Tracks/TEX<id>TRACK.BIN`.
- Platz: Mitte = Position des Platzhalters `track_map_placeholder` + (320, 240) (0x6cc910, 0x6cc91c), Halbe = Size * 0.5.
- Texturecken: 0x590b50 mit a = +0x18, b = +0x1c, c = (a + b) / 2: lokale Ecken (c, a), (-c, a), (-c, -b), (c, -b), gedreht mit Matrix_RotationZ_Angle16 0x40b930 und um den Spielerort verschoben. Ohne "folgt": 0..1.
- Viereck: Ecken +-(Zugabe + Halbe), Kippung um x (0x40b990), Projektion x * f / (f + z) + Mitte + Versatz (0x590dd0), Eckalpha (1 - z / ((Zugabe_y + Halbe_y) * 2/3)) * 128 als Byte (0x6ccc98, 0x6cc7c4; das Byte läuft bei der oberen Kante über, wie im Original), danach mal Zeile +0x34 (0x58f4a2), Texturkoordinaten mal 1 / (f + z) (0x58f517 ff.).
- Beschneidung: Poly2D::ClipToRect 0x58fb10 gegen Mitte +- Halbe des Platzhalters (map+0x68..+0x74, ohne Zugaben), alle Werte linear, Alpha per ftol.
- Symbolfarben (Bytes B, G, R aus 0x5912b0): verfolgtes Auto 0x7313e9, andere Menschen 0x7313dd, KI 0x7313e0, Startlinie 0x7313e6; Symbol CAR_MARKERB bei drehenden Symbolen (+0x32), sonst CAR_MARKER; Reihenfolge Menschen, dann KI. Symbolgröße Zeile +0x24 (Startlinie +0x28/+0x2c) mal 2 * (Zugabe + Halbe) / 2. Symbole nur innerhalb des sichtbaren Kartenausschnitts (PointInPolygon2D).

## Bewusst abweichend oder vermutet

- **Drehrichtung der Paket-Quaternionen**: Objekte ohne Überschreibung werden wie D3DXMatrixRotationQuaternion gelesen (transponiert zu `frontend::PackagePlayer::world`). Betrifft nur `PositionBacking` (180 Grad um y, gleich in beiden Lesarten) und Ruhelagen, die der Code überschreibt.
- **Sichtbarkeit je Objekt** statt über die Elternkette: Abgeleitet aus 0x4f6a10 (macht auch GaugeCluster unsichtbar) und 0x49fec0 (zeigt Kinder einer Gruppe). Sonst wäre der Tacho im Spiel nie zu sehen.
- **Bilder ohne Ressource** (`track_map_placeholder`) werden nicht gezeichnet (vermutet: Texture_FindByHash(0) liefert nichts).
- **ePoly-Mischung** der Karte: MODULATE2X, weil ePoly::ePoly 0x40be70 die Farbe 0x80808080 als Vorgabe setzt (0x80 = 1.0). Die Zustände aus 0x40f3d0 / 0x410550 sind nicht gelesen. Perspektivische Texturierung über rhw = 1 / (f + z) statt projektiver Texturkoordinaten, gleiches Ergebnis.
- **Heller Kasten** (Befund 02.12.2026): `TRACK1001_MAP` ist 256x256 A8R8G8B8, zu 88 % deckend (Alpha 255) und dunkelblau (Mittel B 66, G 55, R 28), Mischart 1. Mit Eckalpha 0x80 · 0.2 und Verdopplung wie world.efx deckt die ganze Kartenfläche rund 20 %. 0x40f3d0 setzt die Zustände über den Effekt (ID3DXEffect), nicht über SetTextureStageState; die Rechnung entspricht damit world.efx. Ob das Original genauso wirkt, braucht ein Vergleichsbild vom Original (XP-Testrechner).
- **Kartendrehung**: Ziel ist die Blickrichtung der Kamera, geglättet mit der Hermite-Folge 0x5919d0 (t = dt * 0.9, 0x6b5ac8). Welche Achsen 0x5910f0 aus der Kameramatrix nimmt, ist nicht gelesen; hier so gewählt, dass die Blickrichtung oben liegt und rechts rechts bleibt.
- **Symbolorte und -drehung**: Das Original rechnet in 0x58f640 über eine nicht entschlüsselte Matrix (local_50) und -(Ecke * 2 * Halbe). Hier liegen die Symbole genau auf ihrem Kartenpunkt (affine Umkehr der Texturecken) und zeigen in Fahrtrichtung (CAR_MARKERB hat die Spitze unten; 180 Grad Drehung wie die Negation im Original). Startlinie quer zur Fahrtrichtung an der Startlinie.
- **HudSettings.features** (Player +0x30): written by 0x4b47a0 from the settings of "Setup Player HUD" ([frontend/optionen-und-pause.md](frontend/optionen-und-pause.md#setup-player-hud)); at first all are on (0x4a9dd0). GetGaugeMode 0x42ebb0 wird als "Tacho an" angenommen (Kamera 1 und andere).
- **Turbo**: Sichtbarkeit der Turboteile über `has_turbo` (das Bit in 0x4a14d0 kommt aus Car::GetTurboBoost-Umfeld, nicht gelesen).

## Offen

- The online widgets in the race are not rebuilt.
- Karte: Rahmen (MAPBACK/TRACKMAPFRAME, 0x58fa50) zeichnet das Original nie (+0x39 = 0 in allen Zeilen), deshalb auch hier nicht. Ziellinie auf Sprintstrecken: zweites START_LINE-Symbol bei [0x78a318] an Rennen +0x55c/+0x560 (0x58e810), hier am Ende der Route (`HudState::has_finish_line`). Der Tausch der Winkel bei rückwärts ([0x78a2fc] == 1) entfällt, weil die Richtung aus der Route kommt. Zoom-Modus 10 fehlt.
- Die FEng-Mischung (MODULATE, Farbreihenfolge B, G, R, A) ist vom Frontend übernommen und dort am Bild geprüft, nicht im PC-Renderer 0x514530 gelesen.
- Hinweis zum Abbild: Datenadressen im .data/.bss-Bereich sind im Abbild 2 gegenüber dem Ghidra-Projekt um 0x10 verschoben (z. B. 0x73619c dort, 0x736194 im Abbild; 0x737850 dort, 0x737840 im Abbild). Code und .rdata stimmen überein; Konstanten oben sind .rdata.

## Eingabe im Rennen

Tastatur und Joystick lesen eine Belegungstabelle (`engine/config/bindings.h`, Schlüssel `bind_*` in `nfsu.ini`, änderbar unter OPTIONS, Controller, und im Launcher). Die Vorgabe der Tastatur ist die Tabelle 0x702c98, die des Joysticks eine eigene (`game/player_input.h`). Escape pausiert immer, die belegte Pausetaste zusätzlich; die Rücktaste verlässt das Rennen und ist nicht belegbar. Beide Umschalttasten sind für das Fenster dieselbe Taste. Aus den Optionen wirken im Rennen außerdem: Schaltung (Drag fährt immer von Hand), Einheit des Tachos (`HudState::metric`), Kartenmodus (`HudSettings::saved_map_mode`), Verfolgeransicht und Sprungkamera.

## Prüfung

| Prüfung | Ergebnis (30.11.2026, Entwicklungsrechner) |
|---|---|
| `uv run --no-project python -I tools/build.py` | baut unter `/W4 /WX`, `nfsu_test` BESTANDEN |
| `nfsu_test hud_` | Formeln (Nadel, Turbo, Sinusreihe, Zifferblatt, Gang, Tempo, Schaltlicht), 12 Zeitformate, Countdown, Sprachtexte (KM/H, MPH, st, nd, GO, WRONG WAY, Race Over, ...), Widgetablauf (Maske, Nadel 129.5 Grad, 3 -> GO -> weg, FadeIn -> Blink -> FadeOut, Rennende), Kartenrahmen 1001, Beschneidung |
| `NFSU_HUD_SHOT=<ordner> nfsu_test <spiel> hud_screenshots` | neun Bilder, siehe oben |
