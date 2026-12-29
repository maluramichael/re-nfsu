# Paket traffic: Verkehr auf den Strecken

XP-Engine. Stand 07.12.2026, Karte 3457.

Auf den Strecken fahren die Verkehrsautos des Originals: Anzahl je Strecke, Stufe und Richtung aus den Spieldaten, Spuren, Tempo und Abzweige aus dem Straßennetz, Nachsetzen um den Spieler herum, Stöße mit Spieler und Gegnern. Die eigenen Gegner weichen aus.

Markierung: **V** = im Code von Speed.exe gelesen (Disassembly aus dem eigenen Speicherabbild) oder in den Dateien nachgemessen, **D** = im Ghidra-Dekompilat des Caliko06-Klons (`census/ghidra`, Commit 78f6fc3) gelesen, **C** = nach Caliko06 `docs/re/traffic*.md`, nicht nachgeprüft, **E** = eigene Regel oder Annahme. Nichts davon ist im Originalspiel zur Laufzeit beobachtet worden.

Adressen globaler Variablen zählen wie unser Speicherabbild. Die Rennstatusfelder liegen dort 0x10 tiefer als bei Caliko06 (Verkehrsstufe hier `[0x78a2f0]`, dort `[0x78a300]`).

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/assets/road_network` | Leser für 0x34121 bis 0x34124 |
| `engine/assets/track_data` | Dichtezonen, Verkehrsfelder der Streckenliste, `CareerEvent::traffic_level` |
| `engine/assets/car_parts` | Gewichte und Lacke der Verkehrsautos in `CarTypeInfo` |
| `engine/game/lane_path` | Zeiger auf einer Spur: Weiterfahren, Abzweige, Spurwechsel |
| `engine/game/traffic` | Aufstellung, Nachsetzen, Fahren, Hindernisse, Treffer |
| `engine/game/traffic_junctions` | right of way at junctions, braking before crests |
| `engine/game/road_obstacle.h` | Hindernis, wie es die eigenen Gegner sehen |
| `engine/scene/traffic_models` | ein `CarModel` je Auto und Lack |

`engine/game/race_simulation` hält den Verkehr getrennt von den Teilnehmern: Er zählt weder für die Wertung noch für die Platzierung.

## Fahrzeuge

`CarTypeInfo` (GLOBALB 0x34600) markiert Verkehrsautos mit Nutzung `+0xc54 = 2` (15 Stück). Gewählt wird nach Gewicht je Bezirk (`+0xc60`, fünf f32), der Bezirk folgt aus der Strecken-id (ab 1000 Spalte 0, V 0x57d000). Alle 31 Strecken liegen in Spalte 0, und dort haben genau sechs Typen ein Gewicht: 4DR_SEDAN02, TAXI02, PANELVAN, PARCELVAN, PICKUP und SUV (V Datei, Test `traffic_data_counts_cars_and_levels`). Busse, Krankenwagen, Feuerwehr und die übrigen fahren also nie.

Ein schon vorhandener Typ wird bis zu 100-mal neu gewürfelt (V 0x4b3ac0, 0x57d000). Der Lack ist einer aus `+0xc80` (Anzahl `+0xd9`, V 0x57cfa0), beim Nachsetzen wird er neu gewürfelt (C 0x59b5d0). Lack-id n gleich Haut `<AUTO>_SKINn` aus `Cars/TEXTURES.BIN` (E; alle 33 Kombinationen haben ihre Haut, Test `traffic_models_assemble`).

## Daten in TRACKB<id>.lzc

| Chunk | Inhalt |
|---|---|
| 0x34121 | Sektionen: Kopf 0x27c Byte, dahinter Knoten zu 0x88 Byte, Sektionen hintereinander |
| 0x34122 | Abzweige, 32 Byte |
| 0x34123 | Kreuzungen, 0x170 Byte |
| 0x34124 | Spawnpunkte, 0x108 Byte |
| 0x3414a Typ 4 | Dichtezonen |

TRACKB1099 hat kein Straßennetz. Über alle Strecken sind es 94 Spawnpunkte (alle in Sektionen der Liste 1) und 49 Kreuzungen, jede von genau zwei Knoten benutzt (V Test `traffic_road_networks_all_tracks`).

### Sektion und Knoten

| Feld | Bedeutung | Beleg |
|---|---|---|
| Sektion +0xa s16 | id 0..127, Spawnpunkt-Sektionen ab 100 | V |
| +0xc s32 | Liste, 1 = Seitenstraße eines Spawnpunkts | V |
| +0x10 s16 | Knotenzahl | V |
| +0x270..+0x27b | Spur vorhanden: 11..16 in Knotenrichtung, 17..22 entgegen | V 0x456e90, 0x456fe0 |
| Knoten +0 | x, y, z | V |
| +0xc / +0x14 | Richtung zum nächsten / vorigen Knoten | V |
| +0x24 / +0x28 | road edge left / right of the node in m, seen in node order | V 0x5aab20 |
| +0x30 / +0x34 | slope to the next / previous node (rise per metre) | V 0x4550c0, 0x4551d0, test `traffic_node_slopes_match_heights` |
| +0x38 | Strecke auf der Rennroute (rückwärts L minus d) | V 0x442570 |
| +0x3c + 2 * Spur | s16 Querversatz in 1/256 m | V 0x442590 |
| +0x6a + Spur | u8 Tempo der Spur in m/s (meist 20, an engen Stellen 6, vereinzelt 0) | V 0x42adf0 |
| +0x3c + 2 * i, +0x6a + i | racing lines i = 0 to 9 (5 * direction + performance class): offset s16 / 256 m, speed u8 m/s; the section has line i when one of its bytes +0x34 + i * 0x34 and the next is set | V 0x432e80 |
| +0x81 / +0x82 | Abzweig, 0xff = keiner | V |
| +0x84 | Bit 25 / 26 Verkehr erlaubt in / gegen Knotenrichtung, Bits 20..24 Kreuzung (31 = keine) | V 0x4420b0, 0x44d570 |

Spurmitte: Knoten plus `(ty, -tx)` mal Versatz, `t` ist für die Spuren 11..16 der Vorwärts-, für 17..22 der Rückwärtsvektor. Beide Richtungen fahren rechts (Test `traffic_lane_path`). Die Fahrtrichtung folgt aus der Spurgruppe, nicht aus der Route: Seite 0 (11..16) gilt als "Rennrichtung vorwärts" (V 0x59aea0).

### Abzweig

`+4` Zielknoten, `+6` Quellknoten, `+9` Zielsektion, `+0xa` Quellsektion, `+0xc` Regel für den Verkehr (2 folgen, 4 zur Hälfte, sonst ignorieren, V 0x583bb0; 4 kommt nicht vor), `+0xd` Fahrtrichtung (D 0x458bd0). Sackgassen verweisen auf sich selbst. Am Sektionsende ohne Abzweig ist Schluss, das Auto wird geparkt (D 0x5a53c0).

### Junction

0x170 bytes: `+0` type, `+4` / `+5` the two sections, `+8` / `+0xa` their nodes. The rest is filled while driving: `+6` / `+7` the nearest traffic car of each road, `+0xc` the road that holds the junction (-1 = free), from `+0x10` on 22 entries of 16 bytes, one per traffic car (used, road, distance, time). All 49 junctions have type 1, and their first road is always the side street of a spawn point (V, test `traffic_junctions_all_tracks`). The code also knows types 2 to 4, they are not built.

### Spawnpunkt

`Stufe * 2 + Richtung` wählt in den Gleitkommafeldern eines von acht Werten.

| Feld | Bedeutung | Beleg |
|---|---|---|
| +0 | Sektion | V |
| +4 | Startknoten je Seite, -1 = keiner | V 0x5ab210 |
| +8 | Verschiebung **entlang** der Knotenrichtung je Seite in m | V 0x4422b0 |
| +0x10 | Faktor mal Spielertempo, mindestens 20 m | V 0x599fc0 |
| +0x70 / +0x90 | Abstand zu Autos derselben Sektion und Richtung, zufällig dazwischen | D 0x59afa0 |
| +0xb0 | Starttempo in mph, höchstens Spurtempo | D |
| +0xd0 + Richtung + 4 * Stufe + 2 * Seite | erlaubt | V 0x599fc0 |
| +0xe0 | Faktor mal Spielertempo, mindestens 120 m | V 0x599fc0 |
| +0x100 | muss unter 6 liegen | V |

Die Seitenstraßen kreuzen die Rennroute. Seite 0 startet am Knoten `+4[0]` in Knotenrichtung, Seite 1 am Knoten `+4[1]` dagegen, jeweils bis zum Knoten der Gegenseite. Das ist der Querverkehr.

### Dichtezone und Streckenzeile

Zone Typ 4: ab `+0x7c` sechs s32 = (min, max) Abstand in m für Stufe 1, 2, 3 (V 0x59b670, 0x59b6a0).

Streckenzeile (GLOBALB 0x34201): `+0xc0 + 2 * Stufe + Richtung` Anzahl der Autos, `+0xc8 + Richtung` Sperrzone am Start entfällt, `+0xcc` Länge der Sperrzone, `+0xd4` Abstand bei der Aufstellung (V Werte, D Bedeutung 0x59aa60, 0x5991a0). Je nach Strecke sind es 6 bis 22 Autos.

## Verhalten

### Verkehrsstufe je Rennen

| Weg | Stufe | Beleg |
|---|---|---|
| Karriere | EventDesc `+0x134` (0 bis 3) | V 0x4b5df0, Sprungtabelle 0x4b62dc |
| Schnellrennen Rundkurs, Sprint, Knockout, Free Run (0x4b5090), Drag | Optionsblock `+0x18` je Rennart, im Speicherabbild 1 | V 0x4ab510, Werkseinstellung E |
| Drift | immer 0 | V 0x4b59b0 |

`+0x134` hieß in der Engine fälschlich `ai_class`. Von den 116 Events haben 38 keinen, 32 leichten, 36 mittleren und 10 dichten Verkehr, alle 19 Drift-Events keinen (Test).

Das Gummiband wählt seine Kurve nach derselben Zahl (Stufe 2 oder 3, V 0x44c0e0). Die Engine hat sie bisher nie gesetzt. Jetzt fahren die Gegner in Events der Stufen 2 und 3 mit der anderen Kurve.

### Two sets of rules

The original places traffic in drag races by other rules than in all other races (0x421a50 asks "is this a drag race", not "is this a race"). The engine chooses the same way (`TrafficSetup::street_rules`, set in `engine/game/race_simulation.cpp`), in quick races and in the career. The start and the new places described below are the **drag rules**. The **street rules** (0x598fb0, 0x59a2c0) of circuit, sprint, knockout and free run are in [module-free-run.md](module-free-run.md#street-rules-of-the-traffic).

### Aufstellung

Auto i versucht bis zu 100-mal (k) den ersten erlaubten Knoten hinter der Strecke `(i + k) * Abstand`, gemessen ab dem Routenanfang (V 0x5991a0, 0x599b20). Nur Straßensektionen (id unter 99) mit mindestens 10 Knoten voraus (V 0x599c40). Zur Hälfte in Rennrichtung (`[0x78a2f4] = 0.5`). Spur: zur Hälfte die des Spielers, sonst bis zu zehn zufällige Griffe, sonst die erste (D 0x599660). Frei ist der Platz außerhalb der Sperrzone am Start, mit Abstand zu anderem Verkehr nach beiden Seiten und nicht kurz vor einem Rennauto (D 0x59aa60, 0x59b1e0). Scheitert die Route, kommt ein Spawnpunkt dran (D 0x598c80), sonst gibt es das Auto nicht. Vor dem Start steht der Verkehr wie alle Autos (V 0x477e09).

### Nachsetzen (TrafficTeleporter 0x598600)

Alle 0,3 s, reihum, höchstens 22 Autos. Ein Auto braucht einen neuen Platz (V 0x5988c0, 0x598a50), wenn

- es geparkt ist, oder
- es "vorbei" ist (voraus in gleicher Richtung und schneller als der Spieler, hinten in Gegenrichtung oder langsamer) und mindestens 250 m Streckenabstand hat;
- ein Auto aus einem Spawnpunkt: wenn es hinter dem Endknoten seiner Querstraße ist ("End of a side street") und kein Spieler unter 20 m/s innerhalb 50 m steht, oder ab 250 m Abstand.

Neuer Platz (D 0x599830): zuerst ein Spawnpunkt (bei Spielertempo unter 20 m/s nur zu 35 %), dann die Route ab 250 m voraus, sonst parken.

Fenster der Spawnpunkte (V 0x599fc0): Die Mitte der Seitenstraße muss 0 bis `Ende - Anfang` Meter vor dem Spieler liegen, Anfang = max(v * `+0x10`, 20), Ende = max(v * `+0xe0`, 120). Das Spiel misst die Lage, bevor es die Fenstergrenzen verschiebt. Bei langsamem Spieler sind es 60 m davor bis 60 m dahinter, und das Auto kommt vom Ende der Seitenstraße her.

Abstand auf der Route (D 0x59b3e0, 0x59b8d0): aus der Dichtezone, in der der Spieler steht. Ohne Zone, oder solange innerhalb 250 m ein Auto unter 1 m/s steht, setzt die Route nichts nach.

### Fahren

- Denken: höchstens ein Auto je zweitem Schritt, reihum (D 0x583350). Ein Auto reagiert also nach 0,4 bis 0,7 s.
- Zieltempo: min(24,5865 m/s, Spurtempo hier, Spurtempo max(1,3 * v, 8 m) voraus) (D 0x583910).
- Hindernis voraus mit Überschneidung (0,5 m plus halbe Breiten): bis 40 m/s Annäherung die Spuren eins und zwei daneben prüfen, zuerst die vom Hindernis weg (V 0x453d8f). Ist keine frei, ab 30 m auf 6 m/s, ab 15 m auf null (D 0x453c60). Von hinten reagiert niemand. Autos aus Spawnpunkten übersehen Rennautos über 20 m/s (V 0x4539cf).
- Sicht, Beschleunigung (3 m/s²), Bremsen (6 und 10 m/s²), Abstand als Stoßstange zu Stoßstange und das Verhalten hinter fahrenden Hindernissen sind eigene Werte (E).
- With a junction on the way a car does not change lanes for an obstacle, it only brakes (V 0x454490, goes before the obstacle goal).

### Junctions

- **Entry:** in every thinking step a car reports to the first junction on its way (V 0x44ca70, 0x583c80, 0x5a55b0), with the distance of its front bumper to the stop line and the time until then. The way begins at the closest node (V 0x5a67d0) and is max(4 * v, 50 m) long, 10 to 40 nodes (V 0x5a58d0).
- **Stop line:** 12 m before the edge of the other road (V 0x5a6e10, 0x5aab20).
- **Right of way** (V 0x5aaca0): the road that holds the junction drives. A free junction goes to the first road (side street) at once, to the second one (race road) only when the nearest car of the first road needs 3 s or more to its line.
- **Waiting** (V 0x454490): at most 6 m/s from 30 m before the line on, 0 behind the line.
- **Release** (V 0x5aaf10, each step from 0x59b6d0): the junction is free when no car of the holding road is closer than 12 m to its line or behind it.
- Two cars on different roads that are both before their lines are no obstacles to each other (V 0x5aad10).
- **Own rules (E):** a car whose front is on the other road already drives on when everybody there stands. The original stops it, and on 1107, where two junctions follow each other closely, both roads then waited for each other for minutes. Hit cars hold no junction.

### End of a side street

- **End node:** once the node closest to a car (V 0x44cf30, 0x5a67d0) lies behind the start node of the other side of its street, the car is marked (V 0x5835f0, `+0x4d0` set at 0x5834c0). Without such a node it is the last node but one, against the node order never less than node 1. The mark only allows a new place while no slow player is near (V 0x5988c0, 0x598b60). The car keeps its target speed, obstacles and junctions and drives on, also into the next road.
- **Real end of the road:** when the way of the car stops and at most one node of it is left (V 0x5a6ce0), the car is taken out (V 0x5834d1, 0x5832a0, mode 0) and always needs a new place (`+0x4d1`). The engine parks it at the last node, up to one node later.

### Crests

A car looks max(1.3 * v, 20 m) ahead for the place where the road drops off most, the largest fall of the slope from one node to the next (V 0x583910, 0x5a6bc0, 0x454f30). If the slope falls by more than 0.1, the target speed is 10 m/s from 10 m before that node on, and rises evenly to the normal target at 40 m (V points at 0x6f0908). The original brakes before crests this way, not before changes of the lane speed as was noted here before.

### Driver skill

The difficulty gives every driver a skill of 9, 4 or 0 (V 0x59b620, stored at `+0x4d8`, read through 0x582f40). Everything that reads it belongs to the racing opponents (0x44b060, 0x44b1b0, 0x44bd10, 0x44c010, 0x44c550, 0x44cac0, 0x44d8b0, 0x44dd30). The two traffic strategies (0x44e020, 0x44e140) and the traffic step 0x583350 do not: traffic drives the same on every difficulty (test `traffic_ignores_difficulty`).

### Treffer

**Abweichung vom Original (entschieden):** Ungestört fährt jedes Auto kinematisch auf seiner Spur (`Vehicle::glide`: eine Bodenabfrage, kein Reifenmodell). Im Original hat der Verkehr Fahrphysik und einen Fahrer.

Der Stoß mit Spieler und Gegnern ist `Vehicle::collide` wie zwischen Rennautos. Das getroffene Auto rollt danach mit Fahrphysik und Vollbremse aus, prallt an Wänden ab und ruht nach 1 s Stillstand. Es stößt auch anderen Verkehr an. Which physics it gets depends on who hit it: the full one for 5 s after a hit by the player and always in drag races, otherwise the simple one of the opponents (`game/mover_choice.h`, `module-dynamics.md` "The second physics class: MellowMover"). Weggeräumt wird es durch das normale Nachsetzen. Ein geparktes Auto ist unsichtbar und ohne Kollision (E). Wird ein Rennauto zurückgesetzt, verschwindet Verkehr im Umkreis von 12 m um die Stelle (E).

Im Drag zählt der Stoß wie jeder andere (ab 35 Totalschaden).

## Eigene Gegner

Die Gegner des Originals fahren auf dem Straßennetz und bekommen ihre Nachbarn von dort. Unsere folgen der Route, deshalb ist das Ausweichen eine eigene Regel (E).

- Straße (`AiDriver::set_obstacles`): Hindernisse, denen sich das Auto nähert und die seine Linie schneiden (Querbewegung bis zur Begegnung eingerechnet). Es rückt die Linie um 2,5 bis 8 m zur Seite, wenn dort Boden ohne Wand ist, sonst bremst es auf die Strecke davor. An stehenden Autos kriecht es mit 3 m/s weiter.
- Drag (`DragRace::set_traffic`, `game/drag_path`): the search for a way takes each traffic car where it will be when the opponent gets there (`ObstacleForecast`), also cars that cross from a side street.
- Hängt ein Auto mit Verkehr immer wieder auf demselben Rücksetzknoten, geht es je Wiederholung 120 m weiter voraus. Nötig auf 1102: Ein Stoß kann ein Auto in eine Rücksetzzone schieben, und der Routenknoten dort liegt 10 m unter der Straße. Ohne die Regel kamen in drei Läufen nur 9 von 12 Autos ins Ziel, mit 263 Rücksetzungen.

Rennen ohne Verkehr fahren unverändert.

## Zeichnen und Anzeige

- Je Auto und Lack ein `CarModel`, beim Rennstart alle geladen. Gezeichnet wird bis 300 m und höchstens 15 m hinter der Kamera (E), auch in der Straßenspiegelung. Kinematische Autos neigen sich mit der Steigung der Spur.
- Lichter wie bei Verkehrsautos (0x56d8d0: Scheinwerferschein 1 mit Car::LightsOnForDraw 0x5693b0, Rücklicht 0,85).
- Die Minimap zeigt keinen Verkehr: `TrackMap::Draw` 0x58e810 zeichnet die Listenabschnitte `[0, 0x1c)`, `[0x1c, 0x20)` und `[0x20, 0x24)`, der Verkehr liegt in `[0x24, 0x18)` (D, Abschnitte nach 0x583350).

## Einstellung

| | |
|---|---|
| `nfsu.ini` | `traffic = original` (Vorgabe) oder `off`. Mit `off` fehlen nur die Autos, das Gummiband bleibt bei der Kurve des Events. |
| `-traffic 0..3` | Stufe fest (None, Light, Medium, Heavy), geht vor Event und ini. Drift bleibt ohne. |
| Launcher | Game: "Traffic as in the original"; Developer: "Traffic" |

Hintergrundläufe lesen die ini nicht, dort gilt die Vorgabe. Im Schnellrennen aus dem Menü gilt die Stufe des Optionsbildschirms ([frontend/quick-race.md](frontend/quick-race.md)), `-traffic` geht vor.

## Horn, passing sound, headlight flash

Horn (0x5251e0) and passing sound (0x525480) are built in `audio/traffic_sounds.*`, see [module-audio.md](module-audio/driving.md#road-turbo-exhaust-traffic). The headlight flash (0x44c2e0) has no visible effect in Speed.exe 1.4, the reason stands there too.

## Offen

- Zustand geparkter Autos im Original (`Car_SetMode` 0x426110) und der Aufrufer von 0x583c00.
- Der Prüffahrer der Zeitfahrten (`-autodrive`) plant im Voraus und sieht keinen Verkehr; mit ihm fährt keiner. Ob die Zeitlimits mit Verkehr zu schaffen sind, ist damit nicht geprüft.
- Dichter Verkehr ist für die eigenen Gegner schwer: Auf 1202 mit `-traffic 3` und `-autodrive` brauchte das Spielerauto 51,3 s statt 38,6 s und hatte lange Berührungen mit Verkehr (vermutlich schiebt die Kriechregel in stehende Wracks).
- Auf XP noch nicht gelaufen, Bildzeit mit 22 Autos dort nicht gemessen.

## Tests

| Datei | Fälle |
|---|---|
| `tests/test_traffic.cpp` | `traffic_road_networks_all_tracks` (alle 31 TRACKB), `traffic_road_matches_route`, `traffic_models_assemble`, `traffic_data_counts_cars_and_levels` |
| `tests/test_traffic_drive.cpp` | `traffic_level_rules`, `traffic_level_per_race`, `traffic_lane_path`, `traffic_start_grid`, `traffic_recycles_around_player`, `traffic_stops_or_passes_obstacle`, `traffic_hit_gets_physics`, `traffic_waits_before_start` |
| `tests/test_traffic_junctions.cpp` | `traffic_junction_right_of_way`, `traffic_brakes_before_crest` (made up roads), `traffic_junctions_all_tracks` (two cars meet at all 49 junctions, from every side), `traffic_long_run_without_jams` (heavy traffic, 5 minutes per track behind a moving player and 2 minutes at each junction), `traffic_drives_past_street_ends` (a slow player at each junction), `traffic_node_slopes_match_heights`, `traffic_ignores_difficulty` |
| `tests/test_free_run.cpp` | `free_run_traffic`: Straßenregeln auf acht Strecken in beiden Richtungen |
| `tests/test_traffic_race.cpp` | `traffic_race_sim` (1001 und 1102 mit je drei Startwerten), `traffic_rules_per_race` (street rules in circuit, sprint and knockout, drag rules in drag races), `traffic_drag_race` (all six drag tracks), `traffic_drag_crossing` (cars from side streets cross the strip) |
| `tests/test_train_traffic.cpp` | `train_hits_traffic`: traffic cars on the rails of 1201, see [module-train.md](module-train.md#traffic-cars) |
