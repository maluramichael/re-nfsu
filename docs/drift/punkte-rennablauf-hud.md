# Drift-Wertung: Punkte, Rennablauf, HUD, Tabellen

Fortsetzung der Spezifikation aus [ablauf-und-multiplikator.md](ablauf-und-multiplikator.md).

## Spezifikation (Fortsetzung)

### 4. Punkte

#### 4.1 StyleItem (0x44 Byte, V aus 0x436070..0x436780 im Abbild)

| Feld | Bedeutung |
|---|---|
| +0x08 | Zeiger auf Beschreibung (0x20 Byte) |
| +0x0c | Postennummer 0..30 |
| +0x10 | Zustand: 2 bereit, 1 läuft (noch nicht gültig), 0 gültig, 3 gutgeschrieben, 4 verfallen |
| +0x14 | aktiv in diesem Modus (Beschreibung +7 & Modusmaske; Drift = 4, Drag = 2, sonst 1 oder 8; 0x4367e0) |
| +0x15 | zählt zur Stil-Summe (Posten 0 im Drift: 0) |
| +0x18 | Stufe (für Posten 0 = Multiplikator) |
| +0x1c | Anzahl gutgeschriebener |
| +0x20 | laufende Punkte ("current") |
| +0x24 | Rohsumme ohne Stufe ("acc") |
| +0x28 | Summe gutgeschrieben ("total") |
| +0x2c | längste Dauer (s) |
| +0x30 | beste Einzelpunktzahl |
| +0x34 | Merker für die Anzeige |
| +0x38 | Stärke (letztes Trigger-Argument) |
| +0x3c | Zeitpunkt letzter Trigger |
| +0x40 | Zeitpunkt Start |

Beschreibung (Chunk 0x34a07 in `Global/GLOBALB.BUN`, 31 Zeilen, Liste in 8): +0 Text-Hash, +6 fortlaufend (1) oder einmalig (0),
+7 Modusmaske, +8 Mindestdauer s (bei Meilensteinen: Punkteschwelle), +0xc Abbruchzeit s, +0x10 Grenze, +0x14 Deckel (0 = keiner),
+0x18 Rate, +0x1c Höchststufe, +0x1d Stufenschritt, +0x1e Höchstzahl (-1 unbegrenzt).

Posten 0 (Drift, Hash 0xa46aaea8): fortlaufend, Mindestdauer 0.1 s, Abbruch 0.3 s, Grenze 50, Deckel 0, Rate 120, Stufe 1/Schritt 0. V

Trigger(x) 0x436230: Abbruch, wenn Höchstzahl erreicht oder Zustand 3/4. Sonst Stärke = x, letzter Trigger = jetzt.
- fortlaufend: Zustand 2 -> 1, Start = jetzt.
- einmalig: `n = Stufe * Rate * x * 1.0 + current` (über 0x4361b0); wenn n die Grenze überschreitet (Rate > 0: n > Grenze,
  Rate < 0: n < Grenze): current = n, Zustand 0, sofort Cancel (gutschreiben). V

Schritt 0x4361b0(dt): `n = Stufe * Rate * Stärke * dt + current`, Deckel > 0: n = min(n, Deckel), Deckel < 0: n = max(n, Deckel);
`acc += min(Rate * Stärke * dt, n)`; Rückgabe n. V

Update je Posten 0x436070(dt), V:

```
t = jetzt - letzter Trigger
wenn t > Abbruchzeit:
    Zustand 0 -> Cancel 0x4364d0: total += current, Zustand 3      // Gutschrift
    Zustand 1 -> Finish 0x436460: current = acc = 0, Zustand 4; Rearm   // Verfall
wenn Zustand 0 oder 1 und t < 2 * dt: current = Schritt(dt)
wenn Zustand 1 und (jetzt - Start) > Mindestdauer und acc jenseits der Grenze: Anzahl += 1, Zustand 0
```

StyleItemTable::Update 0x436940: erst Posten in Zustand 0/3/4 an die Anzeige (0x4a85e0), dann je Posten: Zustand 3 oder 4 ->
Rearm 0x436600, danach Update(dt); Stil-Summe +0x7c = Summe (int) aller Posten mit +0x15. Rearm: ist +0x34 gesetzt, nur löschen
und zurück (ein Bild Verzögerung für die Anzeige); bei Zustand 3: Anzahl += 1, Stufe += Schritt bis Höchststufe (0x4366c0),
+0x2c = max(+0x2c, jetzt - Start), +0x30 = max(+0x30, current); dann current = acc = Start = 0, Zustand 2. V

#### 4.2 Driftpunkte

Je Bild mit I > 0 (Trigger und Schritt im selben Bild, V):

```
Driftpunkte += m * 120 * (I * B) * dt
Rohsumme   += 120 * (I * B) * dt
```

- Gültig ab 0.1 s Dauer und Rohsumme > 50. Vorher ist die Drift "Zustand 1". V
- Ende: 0.3 s ohne I > 0. Gültige Drift wird gutgeschrieben (total += current), ungültige verfällt. V
- Nach dem letzten Trigger rechnet der Schritt noch, solange t < 2 dt, also meist ein weiteres Bild mit der alten Stärke. V Code
- Die Stufe ist der Multiplikator des jeweiligen Bildes: CalcDriftMultiplier liefert r, SetLevel(r) läuft sofort, und
  StyleItemTable::Update rechnet später im selben Bild mit dieser Stufe. Ein neuer Multiplikator gilt also schon im Bild der
  Entscheidung; nur die Entscheidung selbst vergleicht Punkte aus den Bildern davor. V
- Rennende (0x4337a0 mit Zielflag, V Ghidra 39284..39300 und Aufruf 0x4337e3): Update(0), MiscStyle(0), FinishAll 0x436b70
  (Zustand 0 -> gutschreiben, Zustand 1 -> verfallen), Table::Update(dt = 0), Posten 0 deaktiviert.

#### 4.3 Verfall durch Kollision (GetCollisionIntensity 0x43e9d0, V)

```
t = MiscStyleManager::GetTimeSinceLastCollision 0x43f3f0   // 99999.9 ohne Kollision
wenn t >= 0.5 (0x6b7918): +0x11 = 0; return 0
wenn +0x11 == 0: +0x11 = (Art == 3); return Stärke
return 0
```

Art 0: die Stärke kommt 0.5 s lang jedes Bild, Art 3: nur im ersten Bild. Jede erfasste Kollision hat Stärke >= 5, also gilt
immer c > 0.2: m = 1, FinishItem(0) (0x436b40: nur in Zustand 0/1, Finish mit Merker): laufende Drift verfällt (bei Zustand 0
bleibt die Zahl ein Bild für die rote Anzeige stehen, dann 0). Während der 0.5 s (Art 0) gibt es keinen Trigger, also keine
Punkte. Bei Art 3 und c > 5 zusätzlich der Wandposten 2 (4.4). V

#### 4.4 Zusatzposten (nicht in der Rangliste)

| Posten | Auslöser | Wirkung (Rate x Stärke, Stufe) | Mark |
|---|---|---|---|
| 1 Bonusbelag | 3.4, Stärke n/2 | fortlaufend, 100 * n/2 je s, gültig ab Rohsumme 10, Abbruch 1.0 s | V |
| 2 Wand | 4.3, Stärke c | einmalig, -10 * c (Grenze -15) | V |
| 3 Pendeln | 3.4 | einmalig, 100 * Stufe, Stufe 1..5 je Gutschrift +1, zurück auf 1 ohne gültige Drift | V |
| 4..10 Meilensteine | Driftpunkte > 1000 / 3000 / 7000 / 15000 / 20000 / 50000 / 100000 | einmalig 100 / 200 / 500 / 1000 / 2000 / 5000 / 10000 | V |

Diese Posten landen in ihren eigenen Summen und in der Stil-Summe Player+0x9dc, nicht in Posten 0. Die Rangliste nimmt nur
`item0.total` (0x43eb6c). Der Ergebnisbildschirm 0x4acd20 übernimmt die Stil-Summe (+0xbc), beste Drift (int item0+0x30,
+0x148) und längste Drift (item0+0x2c, +0x14c). V Code, U ob und wo der Ergebnisbildschirm die Stil-Summe zur Driftwertung zählt.

### 5. Rennablauf

#### 5.1 Runden, Ende, Platzierung

- Runden aus `[0x78a30c]`, Ende wie jedes Rundenrennen (allgemeine Rennlogik). I
- Punkte je Runde (0x4337a0, V Ghidra): `Runde[i] = max(Runde[i], total - total_bei_Rundenstart)`.
- UpdateLeaderBoard schreibt nach dem Sortieren, wenn [car+0x1c]+0xd gesetzt und Runde < 11: `+0x28 + 4*Runde = Platz` des
  Spielers (1-basiert, 0x43eaa0). V. Endplatz = Platz der letzten Runde (0x4acd20, `Ergebnis[0] = Ergebnis[Runden + 0x47]`,
  nur offline). V Ghidra, I Zuordnung.
- Nach dem Ziel läuft nur noch UpdateLeaderBoard, und nur wenn `[[0x736194]] == 4`. V Code, I Bedeutung (Rennen läuft noch).

#### 5.2 Wertungssätze (BuildLeaderBoard 0x43de90, V)

Satz (0x28 Byte, 4 Stück ab 0x77b190, Liste 0x77b188; Bau 0x43dbb0):

| Feld | Inhalt |
|---|---|
| +0x08 | id (Spieler 0.., Gegner 100 + j) |
| +0x0c | Klasse k (Mensch: eigene, Gegner: kleinste Klasse aller Menschen) |
| +0x10 | Punkte (float) |
| +0x14 | lokaler Mensch (byte) |
| +0x18 | Name |
| +0x1c | Autotyp (für die Anzeige) |
| +0x20 | Skill 0..9 (nur Gegner) |
| +0x24 | Zufallszahl r in [0,1) (bRandomFloat 0x564a80, je Rennen fest) |

Ablauf:
1. Für jeden echten Teilnehmer i < `[0x78a310] + [0x78a318]`: Satz aus id, Name, Autotyp, Klasse. Dabei kmin = kleinste Klasse,
   g = kleinster Wert von `clamp(GetPerformanceMeasure(1), 0, 10)` (0x57f260: `(RideInfo+0x428 - 140) * 10 / (771 - 140)`,
   0x6f0d58/0x6f0d5c).
2. `P = clamp((1.0 - 0.65) * g / 1.0 + 0.65, 0.65, 1.0)` nach 0x700a18 (0x6cc7bc, 0x6b7904, 0x6b7900).
3. Offline: 4 - Menschen synthetische Gegner, id 100 + j, Namen 0x4b3a20. Karriere mit Eventzeilen (`[0x78a32c]`): Name und Auto
   aus Gegnerzeile j (0x43dc10/0x43dbf0/0x4b4010), Skill = Zeile +0x10 + 2*Schwierigkeit, gültig 0..9. Schnelles Rennen: Zufallsauto
   0x4b3c60. Skill -1 -> Wurf 0x4b4590: r' gleichverteilt, Skill = erster Index i mit r' <= Verteilung[d][i].
   Verteilung 0x77a3f0 + 0x28*d (Spieldaten): leicht {0.3, 0.7, 1, ...} -> 0/1/2; mittel {0,0,0,0.3,0.7,1,...} -> 3/4/5;
   schwer {0,0,0,0,0,0,0.25,0.75,1,1} -> 6/7/8. V

#### 5.3 Gegnerpunkte (UpdateLeaderBoard 0x43eb00, V)

```
für jeden Teilnehmer der Rennliste [0x7361f0]:
    lokaler Mensch: Satz(id).Punkte = Posten0(Player).total        // nur gutgeschriebene Punkte
    entfernter Mensch: Satz(id).Punkte = (float) Online-Punkte (0x4134c0)
wenn offline und Zone Typ 6 unter dem Spielerauto (3.5) und Zone+0x1a <= Runde:
    Zone+0x1a += 1
    für j < 4 - Teilnehmer:
        s = Satz(100+j)
        Z = Runde == 0 ? Zone.A[s.k] : Zone.B[s.k]                  // int, Zone+0x94 / +0xa4
        f = lo[s.Skill] + (hi[s.Skill] - lo[s.Skill]) * s.r        // Skill-Satz +0x44 / +0x48
        s.Punkte += 1.0 * Z * f * E * P                            // E = [0x78a370], P = [0x700a18]
Sätze absteigend nach Punkten sortieren (bList::Sort 0x564990, Vergleich 0x43f130), HUD 0x4a3420
```

- Die Gegner punkten nur, wenn der **Spieler** durch eine Zone Typ 6 fährt. Der Zähler Zone+0x1a (s16, in der Datei 0) erlaubt
  eine Gutschrift je Runde; hinkt er nach (Zone verpasst), holt er in Folgebildern in derselben Zone auf, weil er je Bild nur um 1
  steigt. V Code, I Wirkung. U: ob der Zähler bei Neustart zurückgesetzt wird.
- Skill-Spanne lo/hi (Spieldaten, Chunk 0x34b00, 0x77a02c + 0x54*s im Abbild): 0.025/0.1, 0.05/0.2, 0.1/0.3, 0.2/0.4, 0.35/0.5,
  0.45/0.6, 0.65/0.8, 0.75/0.9, 0.85/1.0, 0.95/1.1. V
- E: Karriere aus EventDesc+0x13c (rivals.md 1.1), im Abbild 1.0. U: Wert im schnellen Rennen (I: 1.0).
- Zonen Typ 6 in den Driftstrecken (Zeile 0xb4, Daten V, Felder I): +0x18 Auswahl (Richtung 0 vorwärts, 1 rückwärts), +0x7c Nummer
  1..4, +0x80..+0x90 immer {20, 40, 50, 60, 70} (U, kein Leser in diesem Pfad), +0x94 A[4] (Runde 0), +0xa4 B[4] (spätere Runden).
  Beispiel TRACKB1301 vorwärts: Zone 1: A = 0, B = {11500, 10500, 8500, 6000}; Zone 2: A = {3500, 3000, 2000, 1000}, B wie oben.
  Rückwärtszonen tragen {200, 100, 50, 25}. Alle Werte zur Laufzeit aus der Streckendatei lesen.

### 6. HUD (HudSpeedTrapDrift, ctor 0x4a6f10, Update 0x4a7660, Paket `HUD_Drift.fng`)

Objekte (Namen aus den Zeichenketten im ctor, Zuordnung zum Feld V am Maschinencode):

| Feld | FNG-Objekt | Inhalt |
|---|---|---|
| +0x44 | `3rdperson_driftometer` | Drehung = Winkel + 90 (0x4f6a70) |
| +0x48 / +0x4c / +0x50 | `3rdperson_DriftAngle_Filler` / `_Meter` / `_Angle_degrees` | registriert, im Update nicht beschrieben (U) |
| +0x54 / +0x58 / +0x5c | `90Degrees` / `45Degrees` / `0Degrees` | registriert (U) |
| +0x60 | `Angle_Indicator_DATA` | "%d" Winkel in Grad |
| +0x64 | `SP_DRIFT_TOTAL` | "%d" (int) item0.total, nur im Bild der Gutschrift (Zustand 3), Skript "Highlight" |
| +0x68 | `Style_TotalDrift_Title` | Skript "Highlight" zusammen mit +0x64 |
| +0x6c | `SP_Trick_Point_02` | jedes Bild unsichtbar |
| +0x70 | `drift_multiplier_text` | "X%d" Multiplikator, "Highlight" beim Steigen (0x4a7990) |
| +0x74 | `SpeedTrap_Speed_DATA` | "%d" Schwelle +0x1c, bei x5 "----"; blinkt |
| +0x7c | I: `NextSpeeed_Trap_Indicator` | "%s" Text-Hash 0x4bd1d224 (Ersatz 0xc01a6f63) mit m+1; bei x5 Text-Hash 0x7dd83946 |
| +0x80 | `SlowMessage` | Skript "LosingMult" (+0x12) oder "TooSlowToGain" (+0x13), sonst unsichtbar (0x4a7b80) |
| +0x84 | `WrongWay_CountDown` | "%1.1f" aus HUD+0xa4; Schreiber außer ctor nicht gefunden (U) |
| +0x88 | `Comment_DATA` | Meilenstein-Text (Hash aus Beschreibung +0), 2.0 s (0x4a7920, 0x4a7aa0) |
| +0x8c / +0x90 | `SP_Drift_Point` / `SP_Drift_Title` | laufende Driftpunkte über HudStylePoints 0x4a83c0/0x4a87b0 |

Regeln (V Maschinencode 0x4a7660, Ghidra für 0x4a83c0/0x4a87b0):
- Winkel (DriftGauge 0x4a7b00): `|GetSlipAngle 0x464ed0 * 57.29578|`, 0 wenn car+0x3d8 == 0 oder Vorwärtsgeschwindigkeit < 0,
  höchstens 90.
- Schwellenanzeige: aktuelle Punkte c = (int) item0.current, N = +0x1c. c >= N: gelb 0xffffff00. c < N: Blinken gelb /
  0xff962020, Takt `c <= 0 ? 0.5 : min(0.5, N / c * 0.05)` s (HUD+0xb4 = 0.05).
- Bonusbelag: bei +0x14 == 1 Farbe 0xffffff00, sonst 0xffff8020 auf `[[Player+0x95c]+0x50]+0x50` (U welches Objekt).
- Laufende Drift: "%d" der laufenden Punkte (Posten 0 ohne "xStufe"), Farbe der Stilanzeige, rot 0xff800000 bei Verfall oder
  negativ; verfallene Zahl bleibt 1.0 s (0x6b6b78) stehen.
- Rangliste: 0x4a3420 -> 0x4a3440 kopiert bis zu 4 Sätze (id, Punkte, lokal, Name, Automodell-Hash) in die HudLeaderboard,
  nur wenn HudManager+8 Bit 0x800000.
- Stil-Summe (HudStylePoints +0x44 = Player+0x9dc) zeigt die Zusatzposten. U ob `HUD_Drift.fng` sie sichtbar schaltet.

### 7. Weglassen und Offenes

Kann wegfallen:
- Schattenkopien von Posten 0 (0x73618c, zufällige Größe 5..54, nur Online, Schutz gegen Speicherschreiber): ohne Wirkung offline.
- Online-Zweige (entfernte Punkte 0x4134c0, 0x43a2e0), Splitscreen-Varianten.
- Totcode: 0x43e92f (ein `xor ecx,ecx; test; je`), 0x43eea7 (Bildschirmmeldung statt Rücksetzen).
- Zusatzposten 1..10, falls nur die Platzierung zählen soll (sie fließen nicht in die Rangliste).

Offen (U):
- Welche Kollisionspolygone Belag 3 tragen (mit dem vorhandenen Kollisionsleser in den Strecken 1301..1308 prüfbar).
- Bedeutung von [car+0x1c]+0xd genau; wer Zone+0x1a beim Neustart zurücksetzt.
- Kollisionsart 3 (welche Teilflags +0x15) und die Einheit der Stoßstärke.
- `0x42f650` läuft im Driftrennen mit (Player+0xc4..+0xfc, Radwerte car+0x354..+0x360 >= 4, eigener Multiplikator 1..5,
  Zielbonus 100/500 nach Zeit). Kein Leser in Rangliste oder Drift-HUD gefunden; ob es eine ältere Zählung ist, ist offen.
- Zonenfelder +0x80..+0x90 ({20,40,50,60,70}) ohne Leser in diesem Pfad.
- E im schnellen Rennen; ob der Ergebnisbildschirm Stil-Summe und Driftsumme verrechnet.
- Leser von DriftManager+0x28 (Rücksetz-Countdown) und Schreiber von HUD+0xa4.
- Texte der Hashes (Meilensteine 0x1d1073f0.., 0x4bd1d224, 0x7dd83946): über die Sprachtabellen auflösbar, nicht gemacht.

### 8. Tabellen

Aus der Exe (`.rdata`, alle höchstens 16 Werte):

| Adresse | Werte | Zweck |
|---|---|---|
| 0x6b7880 | 4 float | Tstart je Klasse |
| 0x6b7890 | 4 float | Tlauf je Klasse |
| 0x6b78a0 | 16 int | Schwellen Tab[k][m-1] |
| 0x6b78e0 | 7 int {4..10} | Meilenstein-Posten |
| 0x6b7934 | 6 float {1.388889, 0, 8.333334, 11.111112, 13.888889, 16.666668} | h und T[m] |
| Einzelwerte | 0x6b788c 10.083333, 0x6b78fc 1.0, 0x6b7900 1.0, 0x6b7904 0.65, 0x6b7908 5.0, 0x6b790c 0.1, 0x6b7910 0.2, 0x6b7914 5.0, 0x6b7918 0.5, 0x6b791c 1.5, 0x6b7920 0.25, 0x6b7924 1.0, 0x6b7928 3.0, 0x6b792c 17.88109, 0x6b7930 0.4, 0x6ccc00 2.0, 0x6ccc0c 1.5, 0x6cc7dc 0.5 | |

**Große Tabellen (mehr als 16 Werte), alle aus Spieldaten, nicht aus der Exe; zur Laufzeit lesen, nicht einchecken:**
- **Stil-Beschreibungen**, Chunk 0x34a07 in `Global/GLOBALB.BUN` (Chunkkopf bei Dateiversatz 0x215080, Größe 0x3e8; Abbild: Zeiger
  0x736190, Daten ab 16-Byte-Ausrichtung nach dem Kopf, Lader 0x436000), 31 Zeilen x 0x20 Byte. Für Drift relevant
  (Modusmaske 4) sind Zeilen 0..10:

| Zeile | Hash | fortl. | +8 | +0xc | +0x10 | +0x14 | +0x18 | Stufe max/Schritt | Höchstzahl |
|---|---|---|---|---|---|---|---|---|---|
| 0 Drift | 0xa46aaea8 | 1 | 0.1 | 0.3 | 50 | 0 | 120 | 1/0 | -1 |
| 1 Bonusbelag | 0x1f26fdd1 | 1 | 0 | 1.0 | 10 | 0 | 100 | 1/0 | -1 |
| 2 Wand | 0xec42ba5c | 0 | 0 | 0 | -15 | 0 | -10 | 1/0 | -1 |
| 3 Pendeln | 0x651edb93 | 0 | 0 | 0 | 0 | 0 | 100 | 5/1 | -1 |
| 4..10 Meilensteine | 0x1d1073f0, 0x68df0cfa, 0x0bcb8df8, 0x77d405a2, 0xb9278dd5, 0xecd64585, 0x670b90d0 | 0 | 1000, 3000, 7000, 15000, 20000, 50000, 100000 | 0 | 0 | 0 | 100, 200, 500, 1000, 2000, 5000, 10000 | 1/1 | -1 |

- **Skill-Spanne** +0x44/+0x48 der 10 Skill-Sätze (RacerAITuning, Chunk 0x34b00): 20 Werte, siehe 5.3.
- **Skill-Verteilung** 0x77a3f0 (Abbild), 3 x 10 Werte, Chunk 0x34b00, siehe 5.2.
- **Zonen Typ 6** (Strecken `TRACKB1301..1308.lzc`, Chunk 0x3414a): je Zone 8 Punktwerte, 3 bis 8 Zonen je Strecke.

### Kurzfassung

- Intensität: `I = (v / 10.0833)^2 * |s|` bei |s| > 5 Grad, v > Tstart[k] (ohne gültige Drift oder beim Gegendrehen) bzw. Tlauf[k],
  Fortschritt steigt, nicht rückwärts/falsch. Tstart 15.28/13.94/12.78/10.08, Tlauf 12.5/11.11/9.72/8.33 m/s.
- Punkte: `+= m * 120 * I * B * dt`; gültig ab 0.1 s und Rohsumme `sum(120 * I * B * dt) > 50`; Gutschrift 0.3 s nach dem Ende;
  ungültig oder Kollision (Stoß >= 5) = Verfall und m = 1.
- Bonusbelag B = Zahl der Räder auf Belag 3, wenn >= 2 und v > 0.25 * Höchstgeschwindigkeit.
- Multiplikator 1..5: steigt in gültiger Drift bei Driftpunkten > Tab[k][m-1] (350/1400/4200/11200 bei k = 0) und v >= T[m+1] - 1.39;
  hält bei v >= T[m] + 1.39 (T = 8.33/11.11/13.89/16.67 m/s für m = 2..5), fällt sonst sofort und dann alle 1.5 s.
- Rangliste: Spieler = item0.total; 4 - Menschen Gegner bekommen beim Durchfahren jeder Zone Typ 6 (einmal je Runde)
  `Zone[A|B][kmin] * lerp(lo, hi; r) * E * P`. Endplatz = Rang nach der letzten Runde.
- Zusatzposten (Bonusbelag, Wand, Pendeln, Meilensteine) zählen nicht zur Rangliste.
