# Modul collision: Streckenkollision aus TRACKB

Paket "collision" für Meilenstein 3 (`docs/xp-build.md`). Liest die Kollisionsdaten einer Strecke aus `Tracks/TRACKB<id>.lzc` und beantwortet die Fragen der Fahrphysik: Wo ist der Boden unter einem Punkt, wo steht eine Wand.

## Was es kann

- Liest die fünf Chunks 0x34130 bis 0x34134 aller 31 TRACKB-Dateien und dekodiert jedes Polygon (Ecken, Rechteck, Ebene, Flags, Oberflächenart).
- Findet die Zelle unter einem Punkt über den Quadtree wie das Spiel und sammelt Polygone in einem Rechteck.
- `TrackCollision` implementiert `GroundSource` aus `engine/physics/ground.h`: höchste Bodenfläche unter einem Punkt bis 1 m darüber.
- Bodenhöhe ohne Höhengrenze (Startaufstellung, Rückfall), Strecke gegen Polygone (Wandkontakt entlang einer Bewegung), Kugel gegen Polygone (Eindringtiefe und Schubrichtung).
- Nicht enthalten: Debug-Zeichnen (optional im Auftrag, weggelassen, weil es ohne Änderung an `app/main.cpp` nicht vorzeigbar ist).

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/assets/collision.h/.cpp` | `CollisionData` (Leser, Quadtree, Rechteckabfrage), `CollisionPolygon`, `CollisionCell`, `collision_flag`, `decode_collision_polygon` |
| `engine/physics/track_collision.h/.cpp` | `TrackCollision : GroundSource`, `SurfaceHit`, `SegmentHit`, `SphereContact`, `polygon_kind` |
| `tests/test_collision.cpp` | 6 Testfälle gegen alle 31 TRACKB-Dateien |

## API

```cpp
// assets/collision.h
CollisionData d = CollisionData::load(chunk_file);          // wirft std::runtime_error bei fehlendem Chunk oder falschem Index
d.polygons();                                               // std::vector<CollisionPolygon>, Zeile 0 ist ein Platzhalter
const CollisionCell* c = d.find_cell(x, y);                 // nullptr, wenn dort keine Zelle liegt
d.collect(min_x, min_y, max_x, max_y, indices);             // Polygone, deren Rechteck das Abfragerechteck berührt, ohne Doppelte

// physics/track_collision.h
TrackCollision coll = TrackCollision::load(chunk_file);
GroundHit g;   coll.query(p, g);                            // GroundSource: höchste Bodenfläche bis p.z + 1.0
SurfaceHit s;  coll.surface_below(p, s);                    // dasselbe mit Polygon, Flags, Oberflächenart
               coll.surface_at(x, y, max_z, s);             // höchste Bodenfläche mit Höhe < max_z
float z;       coll.ground_height_at(x, y, z);              // ohne Höhengrenze (wie 0x440ce0)
SegmentHit h;  coll.sweep(from, to, polygon_kind::Wall, h); // erster Schnitt entlang einer Bewegung
std::vector<SphereContact> cs;
coll.sphere_contacts(center, radius, polygon_kind::Solid, cs);  // alle eindringenden Polygone
```

`polygon_kind` ist eine Bitmaske: `Ground` (befahrbar), `Wall` (Flag 2), `Flag8` (Flag 8, meist Decken), `Solid = Wall | Flag8`, `All`.

`GroundHit::is_wall` setzt `query`, wenn die gefundene Bodenfläche steiler als 60 Grad ist (`normal.z < 0.5`). Das ist eine eigene Regel, Speed.exe kennt sie nicht: Dort sind Bodenpolygone immer befahrbar, Wände sind eigene Polygone (Flag 2) und werden über `sweep` oder `sphere_contacts` gefunden.

## Formatfakten

Quellen: Caliko06 `docs/re/track.md` (Abschnitte "Structures" und "Flow" Punkt 5), `docs/re/assets.md` (Tabelle "Chunk ids"), Dekompilat `census/ghidra/decomp_0x401000_0x4a6800.c`. Konstanten aus dem Speicherabbild (Datei-Offset = Adresse - 0x400000).

### Belegt durch Speed.exe (Dekompilat, Konstanten)

| Fakt | Beleg |
|---|---|
| Lader `TrackCollision_LoadChunk` 0x441380 nimmt nur Chunks der obersten Ebene, über `TrackPositionMarker_Load` 0x441ed0 | Dekompilat, track.md "Flow" 1 |
| 0x34130 wmap: ab nächster 16-Byte-Grenze (`(chunk + 0x17) & ~0xf`), Zeilen 8 Byte = 4 x u16 Kind | 0x441380, 0x441530 |
| 0x34131 wcell: 16-Byte-ausgerichtet, Zeilen 16 Byte: f32 x, f32 y, u32 erster widx, u32 Anzahl, Zeile 0 Platzhalter | 0x441380, 0x441660 |
| 0x34132 wsrc: ohne Ausrichtung ab Nutzdaten, Anzahl = Größe >> 5, Zeile 0x20 Byte; Lader schreibt 0xffff nach +6 | 0x441380 |
| 0x34133 widx: u16, ohne Ausrichtung, Anzahl = Größe >> 1 | 0x441380 |
| 0x34134: 16-Byte-ausgerichtet, min xyz +0, max xyz +0x10 | 0x441380 |
| wsrc-Zeile: +0 Markierbyte, +1 Auswahlbyte, +2 Oberflächenart, +3 Flags, +4 s16 z hoch, +6 Körperslot, +8 s16 x[4], +0x10 s16 y[4], +0x18 s16 z niedrig[4] | track.md "Structures", 0x43ff30 |
| x = (s16 << 13) * 2^-16 = s16 / 8; z = ((zhi * 256 + zlo) * 256) * 2^-16 | 0x43fd20, Konstante 0x6cc83c = 2^-16 |
| Auswahlbyte: Bits 0-1 Ecke für min x, 2-3 min y, 4-5 max x, 6-7 max y | 0x43ff30, 0x441660 |
| Flag 0x10: vier Ecken (Körpertyp 4), sonst Dreieck (Typ 3) | 0x43ff30 |
| Flag 0x04: z aller Ecken mal 4.0 | 0x43ff30, Konstante 0x6cc908 = 4.0 |
| Ebene: n = normiert((v1 - v0) x (v2 - v0)), d = dot(v0, n) | 0x43ff30 |
| Boden: `(flags & 0x0a) == 0`; danach sortiert Flag 2, dann Flag 8 | 0x4407b0 |
| Quadtree: Wurzel Knoten 0, 10 Stufen, Ursprung -16384, halbe Breite `(1 << stufe) * 32 * 0.5`, Bit 0 = x obere Hälfte, Bit 1 = y obere Hälfte, Kind 0 = leer, Stufe 1 liefert wcell-Zeile | 0x441530, Konstanten 0x6cc8f4 = 32.0, 0x6cc7dc = 0.5 |
| Rechteckabfrage nur in (-32768, 32767), Zellen ab `floor32`, Schritt 32 | 0x441c10, 0x441500, Konstanten 0x6ccce8, 0x6cc8c8 |
| Innentest: je Kante `(p.x - a.x)(b.y - a.y) - (b.x - a.x)(p.y - a.y)`, innen wenn alle <= 0; Kanten v0v1, v1v2, v3v0, beim Viereck auch v2v3 | 0x4400e0, Konstante 0x6cc7a4 = 0.0 |
| Bodenhöhe z = -(nx x + ny y - d) / nz, gesucht unter p.z + 1.0, zweiter Durchgang ohne Grenze | 0x440a40, Konstante 0x6cc7bc = 1.0 |
| `HasGroundAt` fragt mit z = 99999.1 | 0x440ce0, 0x47c34f8d |
| Strecke gegen Polygon: Vorzeichenwechsel der Ebenenabstände, Schnittpunkt, Innentest über Kreuzprodukte mit der Normale | 0x440450, 0x440200 |
| Bewegungen über 30 m zerlegt das Spiel in Stücke | 0x440e00, Konstante 0x6b7828 = 30.0 |
| Spline der Route ist Catmull-Rom (erste Basismatrix 0, -0.5, 1, -0.5 / 1, 0, -2.5, 1.5 / ...) | `Spline::InitBasis` 0x59c850 |

### Befunde aus den Daten (Tests, alle 31 TRACKB)

| Befund | Test |
|---|---|
| Alle fünf Chunks in allen 31 Dateien (passt zu assets.md, Spalte 31) | `collision_polygons_all` |
| TRACKB1001: 12.253 Polygone, 516 Zellen, 17.158 widx-Einträge; zusammen 290.995 Polygone | `collision_trackb1001`, `collision_polygons_all` |
| Auswahlbyte nennt immer genau min/max der Ecken | `collision_polygons_all` |
| Dreiecke haben v3 == v2, die Kante v3v0 im Innentest schließt sie also | `collision_polygons_all` |
| Zell-x/y ist die Zellmitte (x - 16 Vielfaches von 32); das Spiel liest diese Felder nicht | `collision_polygons_all` |
| widx führt ein Polygon in jeder Zelle, die seine Fläche schneidet (nicht jede, die nur sein Rechteck streift: in 1001 fehlen 237 solcher Paare). Darum reicht für Punktabfragen eine Zelle. | `collision_polygons_all` |
| Flag 2 (Wand) ist immer senkrecht, abs(n.z) < 0.1 | `collision_polygons_all` |
| Flag 4 kommt nur an Wänden vor, und genau diese reichen von z -508 bis 508 (127 mal 4): Wände über die ganze Welthöhe | `collision_polygons_all` |
| Wände ohne Flag 4 (Flags 0x12) haben echte Höhen, der Boden davor liegt in ihrer z-Spanne (446 von 460 in 1001, 1102, 1201, 1304) | `collision_wall_heights` |
| Flag 8: Normalen meist nach unten (1201: 417 mit n.z um -1), vermutlich Decken und Unterseiten | Untersuchung, nicht als Test |
| Flags in 1001: 0x00, 0x01, 0x10, 0x11 (Boden), 0x12, 0x16 (Wand); 1102 und 1201 zusätzlich 0x08, 0x18 | Untersuchung |
| Jede Bodenfläche wird an ihrem Schwerpunkt gefunden (240.688 von 240.688, ohne 141 Splitter unter 0.05 m²) | `collision_ground_every_polygon` |
| 0x34134 z ist in allen Dateien -127..127, trägt also keine Information | Untersuchung |
| Routenknoten (0x34149) liegen nicht immer auf Boden: 1168 von 1311. Auf geteilten Straßen läuft die Route über den Mittelstreifen (1001 Knoten 17..19 hinter den einseitigen Wänden 11106..11110 und 11773), bei 1099 und 1202 auch außerhalb aller Polygone. Dragstrecken 1301..1308: alle 285 Knoten auf Boden | `collision_route_ground` |
| Routenhöhen -26.3 bis 92.3 m; eine Nachbarschaft mit Höhensprung (1001 bei (1915.1, -1386.2), 89.4 auf 68.9 m über 48 m) | `collision_route_ground` |
| Nebenbefund Route: Knoten +0x10 sieht nach f32 Laufstrecke ab Knoten 0 aus (1007 Knoten 17: 2147.0 bei Länge 3128). Nur stichprobenhaft gesehen, nicht geprüft | Untersuchung |

## Abweichungen vom Spiel (bewusst)

- `surface_at` liefert die höchste Fläche unter der Grenze. 0x440a40 nimmt dagegen den ersten Treffer ohne Flag 1, der streng innen liegt, in der Reihenfolge seines Caches (letzter Treffer nach vorn). Der Vertrag in `ground.h` verlangt die höchste Fläche.
- Statt des Cache-Rechtecks mit Radius 8 (0x4407b0) und der Körper-Pool-Verwaltung (0x4412b0, 0x441b90, 160 Polygone je Abfrage) werden alle Polygone beim Laden dekodiert (TRACKB1001: 12.253 Polygone, rund 1 MB) und je Punktabfrage nur die eine Zelle durchsucht (in 1001 im Mittel 33 Polygone).
- Statt Markierbyte +0 entfernt `collect` Doppelte durch Sortieren.
- `sweep` zerlegt nicht in 30-m-Stücke; das ist nur für den Cache des Spiels nötig.
- `query` sucht wie der erste Durchgang von 0x440a40 nur bis p.z + 1. Den zweiten Durchgang ohne Grenze gibt es als `ground_height_at`.
- Bodenpolygone mit abs(n.z) < 1e-4 werden übersprungen (Division durch n.z).

## Offene Punkte

- Bedeutung von Flag 1 (in 0x440a40 nur als "kein schneller Treffer") und von Flag 8 im Spiel (Decken nach Daten).
- Oberflächenart (Byte +2): in 1001, 1102, 1201 und 1301 Werte 0x00 bis 0x1b, Wände haben dort 0x14. Wer sie liest (Grip, Ton, Funken), ist nicht verfolgt.
- Wandkontakte unterhalb des Schwerpunkts übergeht `resolve_wall_contacts` (`game/racing_line.cpp`, Karte 3514, eigene Regel): Die Kugel reicht 0,4 m unter die Fahrbahn und traf sonst die Oberkante von Wänden der Ebene darunter, etwa auf der Brücke von TRACKB1003 bei (960, 359) Wand 34 (z 38,8 bis 51,5 unter der Fahrbahn bei 51,7) oder die Stirnseite der Sprungrampe auf 1105 bei (1288, -911). Das Auto verlor in einem Bild fast alle Fahrt.
- Wandreaktion: Stoß wie 0x46bae0 in `Vehicle::resolve_contact` (`module-dynamics.md`). 0x440e00 gehört zur Kamera (einziger Aufrufer 0x493fbe), die Autos nutzen das Körpersystem mit GJK (0x4655f0..0x46a930), dessen Kontaktsuche hier nicht nachgebaut ist.
- `is_wall` per Neigungsgrenze ist eine Annahme.
- Debug-Zeichnen der Polygone (`engine/scene/collision_debug.*`) fehlt.

## Integrationsnotiz für app/main.cpp

Im Streckenmodus die TRACKB-Datei einmal laden, Route und Kollision daraus bauen und die Starthöhe aus der Kollision statt aus `City::height_near` nehmen. Der erste Routenknoten kann auf einem Mittelstreifen liegen, darum mit Rückfall:

```cpp
#include "physics/track_collision.h"

// in run(), neben std::unique_ptr<City> city; (lebt bis zum Ende der Hauptschleife, im Automodus leer):
std::unique_ptr<TrackCollision> collision;

// im Zweig opt.mode == "track":
const ChunkFile trackb = ChunkFile::load(path_join(tracks, "TRACKB" + opt.track + ".lzc"));
const std::vector<Vec3> route = load_track_path(trackb);
collision = std::make_unique<TrackCollision>(TrackCollision::load(trackb));
log_line("Kollision: %u Polygone", unsigned(collision->data().polygons().size()));
if (route.size() >= 2) {
    Vec3 start = route[0];
    if (!collision->ground_height_at(start.x, start.y, start.z)) start.z = city->height_near(start);
    // ... car_world und Kamera wie bisher
}

// Fahrphysik (anderes Paket) bekommt nur den Vertrag, nur wenn collision gesetzt ist:
const GroundSource& ground = *collision;   // ground.query(rad_position, hit)

// Wandkontakt je Schritt, zum Beispiel für den Wagenkasten als Kugel. Nur den tiefsten Kontakt auflösen:
// Eine Wand besteht aus vielen schmalen Vierecken, an jeder Naht melden zwei benachbarte Polygone denselben
// Kontakt (TRACKB1001 Polygone 11767 und 11768), eine Summe schöbe doppelt so weit.
std::vector<SphereContact> contacts;
if (collision->sphere_contacts(car_center, 1.2f, polygon_kind::Solid, contacts) > 0) {
    const SphereContact* deepest = &contacts[0];
    for (const SphereContact& c : contacts)
        if (c.depth > deepest->depth) deepest = &c;
    car_position = car_position + deepest->normal * deepest->depth;
}
```

Fällt ein Rad durch (query liefert false), kann die Physik wie der zweite Durchgang von 0x440a40 `ground_height_at` fragen und das Auto auf die höchste Fläche setzen.

Bauen und testen: `pwsh -File tools/build.ps1`, Testfälle `collision_*` in `nfsu_test.exe`.
