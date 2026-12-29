# Modul garage: optisches Tuning (Karten 3519 und 3555): style and reputation

Part of [module-garage.md](../module-garage.md).

## Style-Punkte (Karte 3558)

Die Rennen vergeben Style-Punkte, die Vinyls freischalten. Quellen: Dekompilat `census/ghidra/decomp_0x401000_0x4a6800.c` (StyleItem 0x436070 bis 0x436ba0, MiscStyleManager 0x43f240 bis 0x43fbb0, Abrechnung 0x496f00, 0x49e9d0, 0x49f2e0, 0x49f8b0) und `decomp_0x4a6800_0x54c000.c` (HudStylePoints 0x4a8200, 0x4a83c0, 0x4a85e0, 0x4a87b0; 0x4acd20), Namen aus `census/names.tsv`, Windschatten aus `docs/re/ai_draft.md`; nachgelesen im Speicherabbild; Namen, Rennarten und Werte der Posten aus GLOBALB 0x34a07.

### Dateien

| Datei | Inhalt |
|---|---|
| `engine/game/style_points.h/.cpp` | Posten, Auslöser, Abrechnung und Verbuchung. Ohne Grafik, gefüttert mit einem `StyleFrame` je Physikschritt |
| `engine/game/race_simulation_style.cpp` | füllt den `StyleFrame` aus dem laufenden Rennen |
| `engine/hud/hud_model.cpp` | Summe und Meldungen im Rennen |
| `engine/frontend/race_results.*`, `post_race_screens.*` | Seiten `StyleAnimator.fng` und `RewardPopup.fng` |
| `app/post_race.cpp` | verbucht beim Verlassen der Ergebnisseiten |
| `tests/test_style.cpp` | Regeln mit eigenen Zeilen, Tabelle und ganze Rennen mit Spieldaten |

### Posten

31 Zeilen in GLOBALB 0x34a07, je Zeile Name, Rennarten (1 Rundkurs, 2 Drag, 4 Drift, 8 Sprint), laufend oder einmalig, Mindestdauer, Abbruchzeit, Grenze, Rate, Stufen und Höchstzahl. Die Werte liest die Engine zur Laufzeit. Die Zustandsmaschine ist die aus `drift/punkte-rennablauf-hud.md` 4.1. Die Posten laufen in jedem Rennen, nicht nur im Drift (0x430b36 und 0x430b82 stehen außerhalb der Drift-Abfrage, **V**).

| Posten | Auslöser | Mark |
|---|---|---|
| Powerslide | Schräglauf über 5 Grad, über 25 m/s, vier Räder am Boden; Stärke Tempo mal Schräglauf durch 20, höchstens 1 | **V** 0x43f8b0 |
| Hang Time | kein Rad am Boden, über 0,75 m hoch; beginnen nur aufrecht (0,8) und 0,5 s nach einem Stoß | **V** 0x43f550, Höhe über dem Stand **A** |
| 360 | zweimal 170 Grad nacheinander, Gierrate über 2 rad/s beim Beginn, dann über 1, vier Räder am Boden | **V** 0x43f9b0 |
| Near Miss | über 45 mph, ein Auto näher als 1,5 m mit mehr als 90 mph Unterschied, wieder weg (1,875 m) ohne Berührung; Stufe steigt je Mal, ein Autokontakt setzt sie zurück | **V** 0x43f630, Abstand = Lücke zwischen den Grundflächen **A** |
| Drafting | über 20 m/s und Windschatten über 0,25 | **V** 0x43fa90, 0x426300 |
| Shortcut | Zone Typ 9 in Fahrtrichtung, jede einmal | **V** 0x43fb50 |
| Hit Traffic (Abzug) | Stoß ab 5 gegen den Verkehr, Stärke Stoß durch 40 | **V** 0x43fbb0 |
| Clean Section, Clean Lap | je Abschnitt bzw. Runde ohne Stoß über 10; nach einem Stoß setzt der nächste aus und stellt die Stufe zurück. Der Abschnitt 0, den LOS ohne Überfahrt setzt (0x434b50), zählt nicht | **V** 0x43f430 |
| Lead Lap | Runde als Erster beendet | **V** 0x43f430 |
| Head Start | als Erster zwischen 1,0 und 1,5 s nach dem Start, mehr als ein Fahrer | **V** 0x43fa90 |
| NOS Purge | Nitrotaste im Countdown, nicht im Drift und im Drag | **V** 0x431c0f |
| Clean Race | alle Runden ohne Stoß über 10 | **V** 0x43f240 |
| Victory | Erster bei mehr als einem Fahrer; im Drift Erster der Wertung | **V** 0x43f240 |
| Time Bonus | Zeitfahrt unter dem Limit, je gesparte Sekunde | **V** 0x43f240, 0x43f210 |
| Totaled, Blown Engine | Drag: nimmt die ganze Summe wieder weg | **V** 0x43f240 |
| Drift: Bonus Zone, Wall Impact, Chained Drift, sieben Meilensteine | `drift/` 3.4 und 4.4 | **V** 0x43ef30, 0x43e310 |
| Best Lap, Leapfrog (zwei Zeilen) | Rennart 0 in der Tabelle, kommen nie vor | **V** Daten |

Die Stil-Summe ist die Summe der ganzzahligen Posten; der Driftposten selbst zählt nicht mit (0x43db30). Im Ziel kommen die Schlussposten, laufende gültige Posten werden gutgeschrieben, die übrigen verfallen (0x436b70).

### Anzeige im Rennen

`Style_Points_Title`, `SP_DATA` (Summe, blinkt bei Änderung), `SP_Trick_Point` und `SP_Trick_Type` aus den drei Rennanzeigen. Meldungen kommen nacheinander, einmalige Posten vor laufenden, Abzüge zuerst und rot, "+120x2" mit Stufe; jede steht 1 s, 0,5 s, wenn weitere warten (0x4a83c0 bis 0x4a87b0, **V**). Den Spielerschalter dafür (0x42ea07, Bit 0x400) hat der Nachbau nicht, die Anzeige ist immer an **(A)**.

### Nach dem Rennen

- Reihenfolge wie 0x49e100: Ergebnis, Style-Punkte, Belohnungen, PostRaceMenu. `StyleAnimator.fng` erscheint nur mit einer Summe ungleich 0 (0x49e0b0, **V**): Posten laufen nacheinander ein, dann Faktor und Rennsumme; der Balken zeigt den Punktestand durch die nächste Schwelle (0x49f690). 0,6 s je Posten **(A)**.
- Je neuer Zeile der Belohnungstabelle erscheint `RewardPopup.fng` mit "Style Reward" und dem Text aus Zeile +0x1c (0x49e9d0, **V**).
- Verbuchung (0x496f00, **V**): Profil += ganzzahliger Ruf (mindestens 1) mal Summe, nur wenn größer 0, in der Karriere wie im Schnellrennen, beim Verlassen der Ergebnisse. Neustart und Abbruch im Pausemenü verbuchen nichts.
- Der Ruf sind die Rufsterne des gefahrenen Autos (über RideInfo in +0x738, 0x4b4bd0 und 0x4ace67, **V**), siehe "Rufsterne".

### Abweichungen

- Stöße sind die Stoßbeträge der eigenen Kontaktrechnung; die Grenzen 5, 10 und 40 gelten dafür unverändert **(A)**.
- Wird das Auto zurückgesetzt, verfällt ein laufender Sprung (eigene Regel): sonst wäre ein Sturz durch die Welt Hang Time.
- Der zweite Auslöser für Victory beim Rennende ohne Zielankunft (0x43c2ef) ist nicht nachgebaut.

## Rufsterne (Karte 3524)

`game/car_reputation`, Rechnung nach 0x5a05b0 **(V)**. Die Tabelle 0x6ee3d8 nennt 16 Zeilen {Preisart, Slot, Merker}, die Punkte je Stufe stehen in der Preisliste FrontB 0x34a01 ab +0x10. Die Zeilen 0 bis 15 decken dieselben Slots und Preisarten ab wie `visual_price_row`.

| Regel | Quelle |
|---|---|
| Punkte S: je Zeile die Punkte der Stufe des eingebauten Teils. Stock parts give nothing, except the paint: every car leaves the factory with a gloss paint of level 1 (CarTypeInfo +0xc5c), which is 30 points and one lit field | 0x5a0798, 0x4acc5b, 0x4c4294 **(V)** |
| Vinyls: die höchste Stufe der vier Ebenen; Aufkleber: nach dem Platz (Slots 59 bis 64 Stufe 3, 83 bis 112 Stufe 2, 67 bis 80 Stufe 1). Beide Preisarten haben in den Daten 0 Punkte | 0x5a065b, 0x5a06e6 **(V)** |
| Summen A, B, C: Punkte der Stufe 1, 2, 3 aller Zeilen mit dem passenden Merker. In den Daten 310, 720, 1200 | 0x5a05f0 **(V)** |
| Sterne: unter A 2 S / A, unter B 2 + 2 (S - A) / (B - A), sonst 4 + (S - B) / (C - B), höchstens 5 | 0x5a07fa **(V)** |
| Faktor der Style-Punkte: abgerundete Sterne, mindestens 1 | 0x496f00 **(V)** |
| Turniere verlangen Sterne des Karriereautos (Event +0x18: 14 und 20 einen, 30, 38 und 48 zwei, 66, 69, 80 und 92 drei, 102 vier). Geprüft beim Annehmen im Briefing, vor den anderen Sperren | 0x4c5f20, 0x4c60ab **(V)** |
| Meldung 0x710de2c6 bei einem Stern, sonst 0x92ca3bd9 mit der Zahl | 0x4c6186 **(V)** |
| Shown on every screen over `GarageMain.fng` and in every mode, not only in the career: star i from i stars on, ten fields from 0.15, 0.25, ... towards the next star. `Rep_X1` to `Rep_X5` get the colour of the factor that counts. Stars have 0.75 times the size of their picture, the highest one reached and its factor 0.9 | 0x4b061c, 0x4b0fd0 **(V)** |

Eigene Annahmen: Die Garage zeigt die Wertung mit dem markierten Teil; das Spiel wechselt zwischen eingebaut und Vorschau. `-event-id` prüft nichts.

Alle verlangten Sterne sind mit den bis dahin freien Teilen erreichbar (Test `reputation_tournament_lock`). Wie im Original gibt es für fehlende Sterne kein Safety Race (0x5a2040 fragt nur die Leistungsteile): Wer kein Geld mehr hat und nur noch gesperrte Turniere offen sieht, hängt.

Das ist das Original, keine Lücke des Nachbaus (Karte 3595, am Code geprüft): `IsPlayerStuck` (0x5a2040) ist nur wahr, wenn kein anderes Event offen ist und die fehlenden Leistungsteile mehr kosten als das Bargeld. Sind alle freien Teile gekauft (Summe 0) und fehlen nur Sterne, ist es nie wahr, und die Sterne prüft allein das Briefing (0x4c5f20). In der Funktionsliste der Exe gibt es kein Verkaufen von Teilen und kein Wiederholen gewonnener Events; Geld kommt nur aus Siegen und Safety Races. Wer vor lauter gesperrten Turnieren steht, hat im Original keinen Ausweg, und der Nachbau lässt es so (Tests `career_locks_and_safety_race`, `reputation_tournament_lock`).
