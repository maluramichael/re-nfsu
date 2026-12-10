# Modul Drift-Wertung (game/drift_scoring)

Nachbau der Drift-Wertung von Speed.exe: `engine/game/drift_scoring.{h,cpp}`, eingehängt in `RaceSimulation` (Rennart
`DriveMode::Drift`), Anzeige über `HUD_Drift.fng` (`hud/hud_model.cpp`, `update_drift`, `update_leaderboard`), Ergebnis in
`PostRaceResults.fng`. Tests: `drift_scoring`, `drift_race_sim` (`tests/test_drift.cpp`).

## Stand des Nachbaus

- Nachgebaut: Intensität 0x43e540, Multiplikator 0x43e790, Bonusbelag 0x43e6e0 (ohne Eingang, siehe unten), Kollisionsverfall
  0x43e9d0 mit Erfassung 0x43fbb0, Rückwärts/Falschfahrt mit Rücksetzen 0x43ede0, Driftposten (StyleItem 0x436070, Schritt
  0x4361b0, Rearm 0x436600, Merker +0x34 bei Verfall), Wertungssätze 0x43de90 mit Skill-Wurf 0x4b4590, Gegnerpunkte über die
  Zonen Typ 6 in 0x43eb00, Rennende 0x4337a0 (Gutschrift/Verfall), HUD-Felder aus 0x4a7660, Rangliste.
- Eigene Annahmen: Wandstöße zählen als Kollisionsart 3 (Stoß aus `Vehicle::resolve_contact`), Auto gegen Auto als Art 0;
  Gegnernamen sind im Schnellrennen die Autonamen; E (Event-Faktor) = 1.0 im Schnellrennen, in der Karriere
  `EventDesc+0x13c[Schwierigkeit]` mit dem Können der Gegnerzeilen (`game/career_race`); Uhr der Wertung ist die Simulationsuhr; der Rangliste fehlen die
  wechselnden Ansichten 0x4a34c0/0x4a3690/0x4a37d0; Text "GAIN X%d WITH" nach dem Vorgabetext des Pakets.
- Belag je Rad kommt aus der Kollision (wheel+0x150), Belag 3 liegt auf allen Driftstrecken (Test `drift_bonus_surface`); die theoretische Höchstgeschwindigkeit ist das Ende der Integration der Leistungsklasse (vermutet).
- Die Zusatzposten 1..10 (Bonusbelag, Wand, Pendeln, Meilensteine; nur Stil-Summe) führt `game/style_points`
  (`module-garage.md`, "Style-Punkte"); der Meilensteintext erscheint in der Style-Meldung, nicht in `Comment_DATA`.
- Fehlt: die zweite Zählung 0x42f650; Platz je Runde; Online.

## Spezifikation

Quellen: Ghidra-Dekompilat des Caliko06-Klons (Commit `78f6fc3`, `census/ghidra/decomp_0x401000_0x4a6800.c`
Zeilen 46110 bis 46943, 41106 bis 41970, 36039, 39284; `decomp_0x4a6800_0x54c000.c` Zeilen 1232 bis 1330, 5632 bis 5760),
Namen aus `census/names.tsv`, Doku `docs/re/rivals.md` (Abschnitte 1.4, 2, 5), `docs/re/track.md` (Zonen), `docs/re/race_setup.md`
Zeile 26/41. Jede Aussage wurde am Maschinencode im Speicherabbild der eigenen Installation nachgelesen, Werte ebenda,
Streckendaten aus `Tracks/TRACKB13xx.lzc`, Stil-Tabelle aus `Global/GLOBALB.BUN`.

Markierung: **V** = am Maschinencode oder an den Daten geprüft, **I** = gefolgert, **U** = offen.

Adressen: Code und `.rdata` (0x6bxxxx, 0x6cxxxx, 0x70xxxx) sind in Ghidra und Abbild gleich. Globale Variablen in `.data/.bss`
stehen hier mit der **Abbild-Adresse**, die Ghidra-Adresse in Klammern (Versatz meist -0x10):

| Abbild | Ghidra | Bedeutung |
|---|---|---|
| 0x78a335 / 0x73619c | 0x78a345 / 0x7361a4 | Driftrennen (Karriere / zweiter Setzer) |
| 0x78a30c | 0x78a31c | Rundenzahl |
| 0x78a310 + 0x78a318 | 0x78a320 + 0x78a328 | Zahl der echten Teilnehmer in der Schleife von 0x43de90 |
| 0x78a32c | 0x78a33c | Karrierefahrt (Gegnerzeilen aus dem Event) |
| 0x78a370 | 0x78a380 | Event-Faktor `EventDesc+0x13c[Schwierigkeit]` (rivals.md 1.1) |
| 0x78a3ec | 0x78a3fc | Schwierigkeit 0..2 |
| 0x77b188 (Liste), 0x77b190 (Sätze) | 0x77b198, 0x77b1a0 | Wertungssätze, 4 x 0x28 Byte |
| 0x779fe8 + 0x54*s | 0x779ff8 + 0x54*s | Skill-Satz s (RacerAITuning, Chunk 0x34b00) |
| 0x77a3f0 + 0x28*d | 0x77a400 + 0x28*d | Skill-Verteilung je Schwierigkeit |
| 0x736190 | 0x736198 | Zeiger auf die Stil-Beschreibungen (Chunk 0x34a07; Versatz hier -8, V an `ModeFlags_GetRow` 0x435fe3) |
| 0x736184 / 0x736188 | 0x73618c / 0x736190 | Schattenkopie: Feld / Anzahl (Online-Schutz, siehe 7 in `punkte-rennablauf-hud.md`; V 0x436072..0x43607a) |
| 0x7372a0 | 0x7372b0 | Zonenverwaltung |
| 0x7361f0 | nicht gepaart | Teilnehmerliste des Rennens |
| 0x736194 | nicht gepaart | Rennzustand (`[[0x736194]] == 4`, siehe 5.1 in `punkte-rennablauf-hud.md`) |
| 0x73ad2c | nicht gepaart | Uhr der DriftManager-Zeiten +0x20/+0x24 (0x43e822, 0x43ee54), Ticks |
| 0x73ad24 | 0x73ad34 (I) | Uhr der StyleItems und Kollisionen (0x436085, 0x43f405, 0x43fbca), Ticks, 4000 je Sekunde (0x6cca38 = 0.00025). U: ob 0x73ad2c dieselbe Zeit führt (beide 0x1e22 im Abbild außerhalb eines Rennens, das beweist nichts) |
| 0x73457c | 0x73457c | Bildzeit dt in s |
| 0x700a18 | 0x700a18 | Leistungsfaktor der Gegnerpunkte (wird in 0x43de90 geschrieben) |

### 0. Aufbau und Ablauf je Bild

Objekte am Spieler (`Player`, V aus den Aufrufen 0x430b2e..0x430b82 und 0x43dd40):

| Ort | Inhalt |
|---|---|
| Player+0x95c | HudManager (0x435ff0), dessen +0x2c = HudSpeedTrapDrift |
| Player+0x960 | StyleItemTable: 31 Zeiger auf StyleItem (je 0x44 Byte), +0x7c Stil-Summe (float) |
| Player+0x9e0 | DriftManager (Layout unten) |
| Player+0xa40 | MiscStyleManager (Kollisionen) |
| Player+0x4ac | Falschfahrt-Flag (byte) |
| Player+0x58 | Spieler hat das Rennen beendet (0x41e4b0) |
| Player+4 | Auto (`car`), car+0x40 = CarState |

DriftManager (ctor 0x43dc40, Init 0x43dd40, V):

| Feld | Typ | Bedeutung | Start |
|---|---|---|---|
| +0x00 | ptr | Player+0x960 (StyleItemTable) | Init |
| +0x04 | ptr | Player | Init |
| +0x08 | ptr | car (= [Player+4]) | Init |
| +0x0c | int | Leistungsklasse 0..3 des Autos (RideInfo+0x424 über 0x57f150, 0 = schnellste) | Init |
| +0x11 | byte | Kollisionssperre Art 3 (siehe 4.3 in `punkte-rennablauf-hud.md`) | 0 |
| +0x12 | byte | "LosingMult" (Multiplikator fällt) | 0 |
| +0x13 | byte | "TooSlowToGain" | 0 |
| +0x14 | int | Bonusbelag-Faktor 1..4 | 1 |
| +0x18 | int | Multiplikator 1..5 | 1 |
| +0x1c | int | Punkte der laufenden Drift, ab denen der Multiplikator steigt; 0 bei x5 | Tab[k][0] |
| +0x20 | Ticks | Sperrzeit des Multiplikators | 0 |
| +0x24 | Ticks | Rückwärts- bzw. Falschfahrt-Zeit | 0 |
| +0x28 | float | Rücksetz-Countdown (4.0 - t) oder -1.0; zugleich Basis von Rang[Runde] (+0x28 + 4*Runde, Runde < 11) | -1.0 |
| +0x2c..+0x50 | int[10] | Rang je Runde | 0 |
| +0x54 | float | größter bisher gesehener Streckenfortschritt | 0 |
| +0x58 | int | Index des nächsten Meilensteins 0..7 | 0 |
| +0x5c | float | Spitzen-Schräglauf der aktuellen Seite (rad, mit Vorzeichen) | 0 |

Init (0x43dd40): Klasse k setzen, `+0x1c = (int)(Tab[k][0] * 1.0 + 0.5)`, bei Nicht-Online-Spielern die Wertungssätze leeren
(Punkte 0, Zufallszahl neu, Name), dann `item0+0x15 = 0` (0x43db30): Posten 0 zählt nicht zur Stil-Summe (V).

Aufrufreihenfolge je Bild, nur im Driftrennen (`[0x78a335]` oder `[0x73619c]`), V 0x430b14..0x430b82:

1. `0x42f650` (in names.tsv "Player::UpdateDriftRace", eigene Zählung in Player+0xc4..+0xfc, siehe 7 in `punkte-rennablauf-hud.md`, U)
2. `MiscStyleManager::Update 0x43f240(dt)` (Kollisionen erfassen)
3. `DriftManager::Update 0x43e310(dt)`
4. `StyleItemTable::Update 0x436940(Player+0x960, Player, dt)` (Punkte aufsummieren, gutschreiben)

DriftManager::Update 0x43e310 (V):

```
wenn Player+0x58 != 0:                  // Spieler im Ziel
    wenn [[0x736194]] == 4: UpdateLeaderBoard()
    return
UpdateSpeedGate()                        // 0x43ef30, Meilensteine und Spitzen-Schräglauf (3.4)
UpdateReverse()                          // 0x43ede0, Rückwärts/Falschfahrt (3.5)
I = CalcDriftIntensity()                 // 0x43e540 (2)
m = CalcDriftMultiplier()                // 0x43e790 (3.1)
B = CalcBonusZoneMult()                  // 0x43e6e0 (3.3)
c = GetCollisionIntensity()              // 0x43e9d0 (4.3 in punkte-rennablauf-hud.md)
wenn c > 0.2 (0x6b7910):
    m = 1
    FinishItem(0)                        // laufende Drift verfällt
    wenn c > 5.0 (0x6b7914):
        MiscStyleManager::ClearFlags 0x43f420
        wenn +0x11: TriggerItem(2, c)    // Wandposten, negativ
sonst wenn I > 0:
    item0.SetLevel(m)                    // 0x436720
    item0.Trigger(1.0 * I * B)           // 0x436230, Faktor 0x6b78fc = 1.0
    wenn item0.state == 0: Pendelprüfung (3.4)
UpdateLeaderBoard()                      // 0x43eb00 (5 in punkte-rennablauf-hud.md)
HUD SetMultiplier(m)                     // 0x4a7c70 -> 0x4a7990
+0x18 = m
```

### 1. Eingänge je Bild

| Größe | Quelle | Einheit | Mark |
|---|---|---|---|
| Geschwindigkeit v | car+0x3d4 (0x424e10) = CarState+0x394, im Repo `Vehicle::speed()` | m/s | V Adresse, I Einheit (Schwellen wie 17.881 = 40 mph passen) |
| Vorwärtsgeschwindigkeit | car+0x3d0 (0x424e00) = CarState+0x390, `forward_speed()` | m/s, mit Vorzeichen | V |
| Schräglauf s | 0x464ea0 auf CarState: 0, wenn Vorwärtsgeschwindigkeit < 1.0 (0x6b72dc); sonst `wrap((u16)(Blick car+0x3b4 - atan2_16(v car+0x70/0x74)) * 2pi/65536)` nach (-pi, pi] (0x6cc980 = 9.6e-5, 0x6cc97c = pi, 0x6cc978 = 2pi) | rad, mit Vorzeichen | V |
| Gierrate w | car+0xd0, Feld +8 (0x424de0) | rad/s (I: z-Komponente der Winkelgeschwindigkeit, im Repo `yaw_rate()`) | V Adresse, I Bedeutung |
| Belag je Rad | CarState+0x314 + 4*i, i = 0..3 (0x424d40); geschrieben in 0x586d40 aus `GroundQuery::FindSurfaceBelow 0x440a40` (Oberflächenbyte des Kollisionspolygons, im Repo `SurfaceHit::surface`) | Zahl | V Weg, U Bedeutung von 3 |
| Streckenfortschritt | [car+0x1c]+0x14 (0x4081e0, 0x424e80); geschrieben in `RacingCar::UpdateLapCounts` 0x433dae: `+0x14 = (int8)[+8] + 0x434a10(...)`, also gefahrene Runden plus Rundenanteil (Prozent der Route ab Startpunkt, auf 0..100 gefaltet, mal 0.01) | Runden | V |
| Runde | [car+0x1c]+9 (byte, 0x42ac60), Flag [car+0x1c]+0xd (0x432c50) | | V Adresse, I: +0xd = Runde/Rennen abgeschlossen |
| Falschfahrt | Player+0x4ac (0x424f20) | byte | V |
| Kollision | MiscStyleManager: +0x24 Zeitpunkt (Ticks), +0x28 Stärke, +0x2c Art (0 oder 3) | Stärke = Stoßwert des Ereignisses +0x60 | V Felder, I Einheit |
| Leistungsklasse k | RideInfo+0x424 (0x57f150), 0..3 | | V, im Repo `performance_class()` |
| Theoretische Höchstgeschwindigkeit | 0x580240 aus der Beschleunigungstabelle RideInfo+0x410 | m/s | V Aufruf, I Einheit |

Kollision erfassen (0x43fbb0, Schwellen V am Maschinencode 0x43fbb6..0x43fbeb, Rest V Ghidra): nur wenn Stoß +0x60 >= 5.0 (0x6b7840)
und Ereignis höchstens 0.1 s alt (0x6b7834);
bei Stoß > 10.0 (0x6b7830) werden die Misc-Flags gelöscht. Art = 0, wenn bei beiden Beteiligten ein Teilflag `+0x15` 0 ist, sonst 3
(U: was Art 3 bedeutet, vermutlich Welt/Wand). Dann +0x24 = jetzt, +0x28 = Stoß.

### 2. Intensität (CalcDriftIntensity 0x43e540, V)

```
I = 0
p = Fortschritt
wenn p > +0x54:
    sa = |s|                                     // 0x405600 fabs
    gegen = |w| > 0.1 (0x6b790c) und s * w < 0   // Gierrate gegen den Schräglauf
    vmin = (item0.state != 0 oder gegen) ? Tstart[k] : Tlauf[k]
    wenn Zeit +0x24 nicht läuft und sa > 5 Grad (DegToRad(0x6b7908 = 5.0) = 0.08727) und v > vmin:
        I = (v / 10.083333)^2 * sa               // Teiler 0x6b788c
+0x54 = max(+0x54, p)                            // immer
```

- Ohne neuen Höchststand des Rennfortschritts (Runden plus Anteil, 1) keine Intensität: im Stand, rückwärts oder auf schon
  gefahrenem Stück gibt es keine Punkte, Kreisel am Ort also nicht. V (Vergleich 0x43e564, Max 0x43e6c5, Schreiber 0x433dae).
  Der Fortschritt ist eine Gleitkommazahl je Bild; jeder kleine Zuwachs reicht. I: Wirkung in der Praxis.
- Höhere Startschwelle, solange keine gültige Drift läuft (item0.state != 0) oder das Auto gegendreht; während einer gültigen
  Drift reicht die niedrigere. V
- Tabellen (V, Werte aus dem Abbild):

| k | Tstart 0x6b7880 + 4k | Tlauf 0x6b7890 + 4k |
|---|---|---|
| 0 | 15.277779 (55 km/h) | 12.5 (45 km/h) |
| 1 | 13.944445 (50.2 km/h) | 11.111112 (40 km/h) |
| 2 | 12.777778 (46 km/h) | 9.722222 (35 km/h) |
| 3 | 10.083333 (36.3 km/h) | 8.333334 (30 km/h) |

Der Teiler 0x6b788c ist dieselbe Speicherstelle wie Tstart[3] (10.083333 m/s). V Wert, I ob Absicht.

### 3. Multiplikator, Bonusbelag, Meilensteine

#### 3.1 Multiplikator (CalcDriftMultiplier 0x43e790, V)

Geschwindigkeitstabelle T ab 0x6b7934, Index m: T[2..5] = 8.333334, 11.111112, 13.888889, 16.666668 m/s (30/40/50/60 km/h);
h = T[0] = 1.388889 m/s (5 km/h) ist zugleich die Hysterese (0x6b7934), T[1] = 0.

```
m = +0x18; r = m; +0x12 = 0; +0x13 = 0
wenn m >= 2 und (Zeit +0x24 läuft oder v < T[m] + h):        // Halten nicht geschafft
    +0x12 = 1                                                // LosingMult
    wenn Zeit +0x20 läuft und (jetzt - +0x20) <= 1.5 s (0x6b791c): nichts
    sonst: r = m - 1; +0x20 = jetzt
sonst:
    wenn Zeit +0x20 läuft:
        +0x13 = 1                                            // TooSlowToGain
        wenn (jetzt - +0x20) > 1.5 s: +0x20 = 0
    sonst wenn m < 4 und v < T[m+1] - h:
        +0x13 = 1; +0x20 = 0
    sonst:
        +0x20 = 0
        wenn item0.state == 0 und m < 5 und item0.current > +0x1c:
            r = m + 1
+0x1c = r < 5 ? (int)(Tab[k][r-1] * 1.0 + 0.5) : 0           // 0x43e97c
return r
```

- Halten von x2..x5: v >= 9.72 / 12.50 / 15.28 / 18.06 m/s (35/45/55/65 km/h). V
- Steigen von x1..x3: v >= 6.94 / 9.72 / 12.50 m/s (25/35/45 km/h); von x4 nach x5 ohne Geschwindigkeitsprüfung. V
- Der erste Abstieg kommt sofort, jeder weitere nach 1.5 s, solange zu langsam. Nach einem Abstieg 1.5 s kein Aufstieg. V
- Steigen nur während einer gültigen Drift (item0.state == 0) und nur, wenn die Punkte **dieser** Drift (item0+0x20, mit
  Multiplikator) die Schwelle überschreiten. Der Multiplikator bleibt zwischen Drifts erhalten, solange Tempo und Kollision es
  erlauben. V Code, I Spielgefühl.
- Zwischen "Steigen ab T[m+1] - h" und "Halten ab T[m+1] + h" pendelt der Wert im 1.5-s-Takt. V Code, I Wirkung.
- Kollision (c > 0.2) setzt m = 1 in Update (siehe 0). Der Abbruch über 0x43e92f ist toter Code (Ghidra: "unreachable"). V

Schwellen Tab[k][m-1] (int, 0x6b78a0 + 16k + 4(m-1), 16 Werte, V):

| k | x1 -> x2 | x2 -> x3 | x3 -> x4 | x4 -> x5 |
|---|---|---|---|---|
| 0 | 350 | 1400 | 4200 | 11200 |
| 1 | 300 | 1200 | 3600 | 9600 |
| 2 | 250 | 1000 | 3000 | 8000 |
| 3 | 200 | 800 | 2400 | 6400 |

#### 3.2 Rückwärts und Falschfahrt (0x43ede0, V)

```
+0x28 = -1.0
wenn Player+0x4ac (Falschfahrt) oder Vorwärtsgeschwindigkeit < 0:
    wenn Zeit +0x24 nicht läuft: +0x24 = jetzt
    t = jetzt - +0x24
    wenn t > 1.0 + 3.0 (0x6b7924 + 0x6b7928): +0x24 = 0; Player::ResetToRoute 0x4314a0
    wenn t > 1.0: +0x28 = 4.0 - t                 // Countdown
sonst: +0x24 = 0
```

Während +0x24 läuft: keine Intensität (2), Multiplikator >= 2 fällt (3.1). V. Leser von +0x28 außerhalb: keiner gefunden (U).

#### 3.3 Bonusbelag (CalcBonusZoneMult 0x43e6e0, V)

```
n = Zahl der Räder i = 0..3 mit Belag[i] == 3
B = 1.0; +0x14 = 1
wenn n >= 2 und v > 0.25 (0x6b7920) * TheoreticalTopSpeed (0x580240):
    B = n; +0x14 = n
```

B multipliziert die Stärke der Drift (0). Belag 3 ist ein Oberflächenbyte der Kollisionspolygone (V Weg 0x586d16..0x586d40,
U welche Flächen es tragen). Kein Zonenpolygon. V

#### 3.4 Meilensteine, Bonusposten und Pendeln (0x43ef30 "UpdateSpeedGate", V)

Der Name täuscht: 0x43ef30 macht kein Geschwindigkeitstor.

```
wenn item0.state != 0:                            // keine gültige Drift
    +0x5c = 0; +0x58 = 0; ResetItemLevel(3)       // Pendelkette zurück auf Stufe 1
    return
wenn +0x14 > 1: TriggerItem(1, +0x14 / 2.0)       // Bonusbelag-Posten, Wert vom Vorbild
wenn +0x58 < 7:
    j = Liste 0x6b78e0[+0x58]                     // {4,5,6,7,8,9,10}
    wenn item0.current > Beschreibung(j).+8:
        item(j).Trigger(1.0); +0x58 += 1
        HUD Comment_DATA = Beschreibung(j).+0  (Text-Hash, 2 s sichtbar)
Spitzen-Schräglauf: s neu lesen
    wenn +0x5c == 0: +0x5c = s
    sonst wenn s * +0x5c > 0 und |s| > |+0x5c| (gleiche Seite, weiter): +0x5c = s
```

Pendeln in Update (nur bei I > 0 und item0.state == 0, 0x43e455..0x43e507):

```
wenn s * +0x5c < 0 und |s| > 0.4 / 1.5 (= 0.2667 rad, 0x6b7930/0x6ccc0c):
    wenn |+0x5c| > 0.4 rad und v > 17.88109 m/s (40 mph, 0x6b792c): TriggerItem(3, 1.0)
    +0x5c = s
```

#### 3.5 GetCurrentDriftSpeedGate (0x43f0e0, V)

Sucht die Zone Typ 6 unter dem Auto: `Zone_Find 0x4436d0(Verwaltung 0x7372a0, Typ 6, Punkt = car+0x800, Auswahl = vtable+0x40
von [car+0x2c])`. V: Aufruf und Register (0x43f0ee..0x43f11b), Zone_Find vergleicht Zone+0x18 (s8, -1 = immer) mit der Auswahl und
prüft Hüllrechteck und Polygon gegen die xy an car+0x800. I: car+0x800 ist die Position, die Auswahl ist die Fahrtrichtung
(rivals.md 8: vtable +0x40 der Racer = `[0x78a2fc]`; passt zu den Zonen mit Auswahl 0/1 in 5.3 in `punkte-rennablauf-hud.md`). Nur die Gegnerwertung (5.3) nutzt das.

Weiter mit 4 bis 8 (Punkte, Rennablauf, HUD, Tabellen): [punkte-rennablauf-hud.md](punkte-rennablauf-hud.md).
