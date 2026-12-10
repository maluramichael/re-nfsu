# Rennen: Formate der Streckendaten

## Belegte Formatfakten

### Route 0x80034147 (TRACKB)

Container mit drei Kindern 0x34148, 0x34149, 0x3414a in dieser Reihenfolge (V `TrackPath__Parse` 0x4434d0, Disassembly: Größen werden durch 40, 20 und 180 geteilt).

| Feld | Bedeutung | Beleg |
|---|---|---|
| 0x34148 +1 u8 | Rundkurs | V 0x443920, 0x443d60; F: 1001..1008 = 1, 1102..1109 = 0, passt bei allen 16 Rennstrecken zu TrackInfo +0x69 (Test `race_all_tracks_load`) |
| +2 / +4 s16 | erster Knoten, Ende exklusiv | V 0x443630 |
| +6 s16 | Splinepunkte | V 0x4432a0 |
| +8 / +0x10 f32 | Strecke = t * (+0x10) + (+8) | V 0x443a10; F: in allen Dateien 0 und 1 |
| +0xc f32 | Länge in Metern | V 0x4432a0; F: 2910,5 (1006) bis 8236,1 m (1107) |
| 0x34149 +0/+4 f32 | x, y | V 0x443630 |
| +8 u8 | Index der Route | V 0x443920 |
| **+0xa/+0xc/+0xe s16** | weitere Nachbarknoten, -1 = keiner | **V 0x443a10** (Schleife über Versatz 10, 12, 14). Neu gegenüber track.md, dort "+9..+0x13 U" |
| **+0x10 f32** | Strecke ab Routenanfang in Metern | **V 0x4437e0** (liest Knoten +0x10 als Strecke und vergleicht mit einer Streckenangabe); F: steigt in allen 31 Dateien streng monoton. Neu gegenüber track.md |
| Abschlussknoten | Bei Rundkursen liegt nach `end` ein Knoten, der den ersten wiederholt und Strecke 0 trägt | F: TRACKB1001 Knoten 99 = Knoten 0 |

Das Streckenmaß der Knoten ist die Splinelänge, nicht die Polylinie (1001: 4410,57 m gegen 4398,3 m Sehnensumme). `Route` interpoliert linear zwischen den Knoten, übernimmt aber deren Strecke, damit Prozentwerte und Zonenstrecken zum Original passen.

Manager der Route: Der Lader 0x4441f0 übergibt `push 0x7372a0` an 0x4434d0, und 0x443450 schreibt +8 Anzahl Routen, +0xc Routen, +0x10 Anzahl Knoten, +0x14 Knoten, +0x18 Anzahl Zonen, +0x1c Zonen, ab +0x20 erste Zeile je Typ (V Disassembly). Die Basis ist also 0x7372a0, nicht 0x7372b0 wie in track.md; die Feldversätze dort stimmen. Zone_Find wird ebenfalls mit `ecx = 0x7372a0` gerufen (0x430e50).

### Zonen 0x3414a (0xb4 Byte)

| Feld | Bedeutung | Beleg |
|---|---|---|
| +0 s32 | Typ, Zeilen nach Typ sortiert | V 0x443450 (erste Zeile je Typ 0..10) |
| +4/+8 | Ziel x, y (Typ 3) | V 0x427ed0 |
| +0xc/+0x10 | Richtung | V 0x430e00 (Typ 1), 0x427ed0 (Typ 3) |
| +0x14 f32 | z-Grenze: 0 = immer, sonst nur, wenn das Auto tiefer ist | V 0x427ed0 (Disassembly 0x427ed9..0x427ef4) |
| +0x18 s8 | Auswahl: -1 = immer, sonst Vergleich mit `[0x78a2ec]` | V 0x443710 und 0x430e38. I: Fahrtrichtung, weil TRACKB1001 Zone 21/22 als Paar mit Auswahl 1/0 und Gegenrichtung vorliegt |
| +0x1c..+0x24 f32 | Strecken auf der Route (Mitte, Anfang, Ende) | I: passen in 1001 und 1102 genau zu den Knotenstrecken, an denen die Route vorbeiführt; 0x4435e0 spiegelt sie rückwärts |
| +0x28..+0x34 | Hüllrechteck | V 0x4436d0 |
| +0x38 / +0x3c | Eckenzahl, bis zu 8 xy-Paare | V 0x443752 |

Typen (V wenn nicht anders vermerkt): 0 keine Falschfahrt (0x430e9e), 1 Richtung ersetzt die Route (0x430ea4), 2 Zurücksetzen auf die Route (0x427f53 setzt car+0x87c, `Car__ServiceResetRequest` 0x4264d0 ruft dann `Player__ResetToRoute` 0x4314a0), 3 Zurücksetzen auf Ziel und Richtung (0x427efc), 10 Streaming (track.md). Typen 4, 5, 8, 9 werden hier nicht ausgewertet (U). Sowohl der Spieler (0x430e00, aus 0x430730) als auch KI-Rennfahrer prüfen die Rücksetzzonen (V 0x44b631 Typ 2, 0x44b64b Typ 3; die Auswahl kommt bei der KI aus dem virtuellen Aufruf +0x40 des Fahrers, Bedeutung U).

### Marker 0x34146 (0x30 Byte, ab 16-Byte-Grenze)

Zeilen beginnen an `(Kopf + 0x17) & ~0xf` (V 0x441ed0). +8 Namenshash, +0xc Ordnungszahl (Ganzzahl), +0x10 xyz, +0x20 u16 Winkel (race_setup.md, V 0x422580). Die Namen stehen in Speed.exe als Zeichenketten (V Abbild, Ladebefehle in 0x434810 und 0x422580):

| Name | Hash | Adresse der Zeichenkette | TRACKB1001 |
|---|---|---|---|
| ForwardStartingPosition | 0x8e55c895 | 0x6cae20 | 8 Plätze, 17,1 Grad |
| BackwardStartingPosition | 0x8f90f7bf | 0x6cae04 | 8 Plätze, 197,1 Grad |
| ForwardStartLine | 0x6a56b90a | 0x6ca560 | 1 |
| BackwardStartLine | 0xeec70374 | 0x6ca4fc | 1 |
| SplitTimeBoundary1 / 2 / 3 | 0xe5fae1cf / d0 / d1 | 0x6ca54c / 538 / 524 | 1 / 1 / 0 |
| ForwardFinishLine / BackwardFinishLine | 0xc96cd7fd / 0xdbe66fa7 | 0x6ca510 / 0x6ca4e8 | 0 (Sprints haben sie: 1102 Ziel bei 86,3 %, nicht beim Rückfallwert 97,5 %) |

Alle 20 Marker von 1001 haben einen dieser Namen (Test `race_markers_1001`). `MARKER_DIRECTION_AID` (0x431020) ist kein Positionsmarker, sondern der Name eines Solids (I: Richtungspfeil; Liste 0x743c70, `Solid_FindInAllLists`). Winkel: `atan2(y, x) = Winkel * 2pi / 65536`; die Startplätze von 1001 zeigen damit in beiden Richtungen höchstens 2,2 Grad neben die Routenrichtung, und auf allen 16 Rennstrecken führt die Fahrt ab Startplatz 1 in beiden Richtungen ins Ziel (`race_all_tracks_drive`).

### Streckenliste 0x34201 (GLOBALB, 0xfc Byte, 31 Zeilen)

| Feld | Bedeutung | Beleg |
|---|---|---|
| +0x00 char[0x20] | Name, "CT1 - Market St." | I (F) |
| +0x20 char[0x20] | "Location1\Track_1001" | I (F) |
| +0x40 char[8] | Region "L1RA" (STREAML1RA.BUN) | I (F, 0x4496a0 baut TRACKS\STREAM%s.BUN) |
| +0x48 char[0x20] | "Location1\RegionA" | I (F) |
| +0x69 u8 | offene Route (Sprint, Drag) | V 0x4b4ac5 schreibt `[0x78a318]`, 0x434810 wählt damit das Ziel |
| +0x6c s16 | Strecken-id | V 0x441fe0 |
| +0x74 u32 | 0x71 Rundkurs, 0x24 Sprint, 0x02 Drag, 0x08 Drift | U, roh übernommen |
| +0xa8 s16[8] | KI-Startsektion je Richtung und Fahrzeugklasse | V 0x435d30 (race_setup.md) |
| +0xc0 s8[8] | Verkehrsmenge | V traffic.md |
| +0xdc char[0x20] | Anzeigename | I (F) |

### Karriere 0x34a02 (FrontB, 0x14c Byte)

Feldtabelle aus Caliko06 `tools/re/events.py` und race_setup.md (V 0x5a2350, 0x4b5df0): +0 id, +8 Modus, +0x78 acht Etappen (u16 Strecke, u8 Runden, u8 Richtung), +0x98 Anzahl, +0xd4 drei Gegner zu 0x1c Byte, +0x128 Anzahl Gegner. Test: 116 Events, 142 Etappen, jede Strecken-id steht in der Streckenliste.
