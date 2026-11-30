# Modul world_render: Stadt zeichnen

Karte #3253, Paket "world_render". Ziel: die Stadt so zeichnen, wie das Spiel es tut. Straße sichtbar, Texturen vollständig, Sektionen nach Kameraposition, Detailstufen nach Entfernung, Himmel, Culling wie im Original.

Marken wie bei Caliko06: **V** = im Code oder in den Daten nachgelesen (Adresse oder Datei genannt), **I** = gefolgert, **U** = offen.

## Was das Modul kann

- Liest die Streamingtabellen einer Strecke aus `TRACKB<id>.lzc` (Blöcke, Grenzpolygone, Sichtlisten, Immer-Liste) und die Streckentabelle aus `GLOBALB.BUN` (Region, also welche STREAM-Datei).
- Lädt alle Blöcke, die die Strecke braucht, aus `STREAM<region>.BUN` und `STREAM<region>_<id>.BUN` (Texturpakete, Solids, Sektionen) sowie die Texturen aus GLOBALB, INGAMEB und `TEX<id>TRACK.BIN` (Himmel).
- Wählt je Bild die Sektionen nach dem Grenzpolygon, in dem die Kamera steht, verwirft Platzierungen nach Ansichtsflags, wählt die Detailstufe nach projizierter Größe und testet den Platzierungsquader gegen die Sichtpyramide.
- Zeichnet je Textur mit dem Zustand aus dem Texturrecord: Alphatest, Alphamischung oder additiv. Undurchsichtiges kommt zuerst, Gemischtes danach.
- Zeichnet die Himmelskuppel SKYDOME vor allem anderen.
- Zeichnet das 60-Byte-Vertexformat (Zuschauer, Fahnenmädchen) in Ruhehaltung.
- Liefert eine Blickmatrix für die rechtshändige Z-oben-Welt. Mit `Mat4::look_at` ist das Bild spiegelverkehrt (siehe Befund 6).

Ergebnis vorher und nachher: `~/.claude/screenshots/re-nfsu/3253/world_render-vorher-1001-start.png` (keine Straße, weiße Flächen, Absperrungen übereinander) und `world_render-1001-knoten00-start.png`, `-knoten33.png`, `-knoten66.png`, `world_render-1201-knoten03-L1RB.png` (andere Strecke, andere Region, Block aus der Streckendatei `STREAML1RB_1201.BUN`).

## Dateien und API

| Datei | Inhalt |
|---|---|
| `engine/assets/track_stream.h/.cpp` | `TrackStream load_track_stream(trackb, track_id)`: `rows` (0x34107), `boundaries` (0x34151 + 0x34152), `always` (0x34154), `find_boundary(x, y)`; `std::vector<TrackInfo> load_track_infos(globalb)` (0x34201) |
| `engine/assets/texture_material.h/.cpp` | `std::vector<TextureMaterial> load_texture_materials(file)`: je Textur-Hash `alpha_test`, `blend` (None, Alpha, Additive), `scroll` |
| `engine/assets/scenery_lod.h/.cpp` | `load_scenery_lods(file)`: Detailstufen-Schwellen je Slot (0x34102 +0x18), die `assets/scenery.h` nicht liest |
| `engine/scene/world_view.h/.cpp` | Regeln ohne D3D: `player_view_flags`, `placement_visible`, `projected_size`, `choose_lod`, `select_sections`, `wanted_sections`, `Frustum`, `world_view_matrix` |
| `engine/scene/city.h/.cpp` | `City`: Laden und Zeichnen, `CityView`, `CityDrawStats` |
| `engine/gfx/model.h/.cpp` | `Model::draw_world(device, textures, materials, world, WorldPass)`, `MaterialTable`, Vertexformat 60 Byte; `Model::draw` (Autos) unverändert im Verhalten |
| `tests/test_world_render.cpp` | 7 Fälle gegen echte Dateien, dazu `world_render_shots` (Bildbelege, nur mit `NFSU_SHOT_DIR`) |

Wichtigste Aufrufe:

```cpp
City city(d3d, textures, data_dir, 1001);   // Strecke laden (wirft mit lesbarer Meldung)
CityView v;                                 // eye, forward, view, projection, viewport_width, flags
city.draw(d3d, textures, v);                // setzt VIEW/PROJECTION; Himmel, Undurchsichtiges, Gemischtes; Zustände zurück
city.last_stats();                          // Grenzpolygon, Sektionen, gezeichnete und verworfene Platzierungen
City::clear_color();                        // schwarz wie das Spiel
```

Die alte Schnittstelle bleibt, damit `app/main.cpp` unverändert baut: `City(d3d, textures, stream_path)` lädt die ganze Datei ohne Streckendaten (alle Sektionen außer 2601..2699, kein Himmel), `draw(d3d, textures, eye, max_distance)` holt Ansicht und Projektion mit `GetTransform` vom Gerät, `height_near(p)` liefert jetzt die Oberkante des niedrigsten flachen Straßenstücks über p.

Bildbelege erzeugen:

```
set NFSU_SHOT_DIR=D:/.../.local/shots
set NFSU_SHOT_TRACKS=1001:0,33,66;1201:3        (Routenknoten; "1001:@x,y,z,dx,dy" blickt von (x+dx, y+dy, z) auf (x, y, z))
.local/bin/nfsu_test.exe <spiel> world_render_shots
```

## Befunde

### 1. Straße fehlte: Alphatest (V)

Die Straße ist da und hat ein unterstütztes Format (24 Byte). Alle Straßenstücke `TRS*_ROAD*` sind Platzierungen mit Flag 0x200 und Einheitsmatrix, ihre Vertices liegen schon in Weltkoordinaten (Python-Prüfung STREAML1RA: Quader der Platzierung = Quader der Vertices). Verschwunden war sie, weil `model.cpp` für die ganze Stadt Alphatest mit Schwelle 0x40 einschaltete. Das Texturalpha der Straße ist aber die Nässemaske für `worldreflect.efx` ("reflect = IN.color.w * dc.w * reflected_sample", `fx/worldreflect.efx`, XOR 0xaa) und meist klein.

Das Spiel nimmt Alphatest und Mischen aus dem Texturrecord, nicht aus dem Mesh. `RenderQueue_BindMaterial 0x40f3d0` bekommt den Record (TexturePack_FixEntries 0x545900 schreibt bei +0 den GPU-Eintrag, dessen +0x18 die D3D-Textur ist):

| Record | Wirkung | Beleg |
|---|---|---|
| +0x55 == 1 | ALPHATESTENABLE, ALPHAREF 0xaa | 0x40f436: `cmp byte [ebx+0x55], 1`, `mov esi, 0xaa; mov edi, 1` vor `call 0x410650` |
| +0x56 == 1 | SRCBLEND 5 (SRCALPHA), DESTBLEND 6 (INVSRCALPHA) | 0x40f4ab..0x40f4cc: `mov edi, 5`, `mov esi, 6`, `call 0x410550(1)` |
| +0x56 == 2 | DESTBLEND 2 (ONE), additiv | ebenda, `mov esi, 2` |
| +0x56 != 0 | ZWRITE 0 (außer Auto-Effekt Slot 5) | 0x40f53e |
| +0x52 | UV-Verschiebung | 0x40f3d0 (render_pc.md "Correction and additions") |

Gegenprobe an den Namen in STREAML1RA (1.416 Records): +0x55 = 1 bei ORG_FERN24, ARC_FENCE_GRATE, XW_OLDWOODENFENCE; +0x56 = 1 bei ORG_FLOWERRED, OBJ_WIRES_HANGING; +0x56 = 2 bei SGN_FUZZ_DELI_NEON, ARC_ST_BUILD05_LIT; Straße RDP_ROAD_AA: +0x55 = 2, +0x56 = 0, also weder Test noch Mischen. Test `world_texture_materials`.

Farbe nach `world.efx` (Technik `world_fixed`): ColorOp und AlphaOp Modulate2x aus Textur und Vertexfarbe (V, `fx/world.efx`).

### 2. Weiße Flächen und übereinanderliegende Absperrungen: Rennüberlagerungen (V)

Die weißen Tafeln am Start waren die Absperrungen aller Rennen zugleich. Sektionen 2601..2617 enthalten je Rennen andere Absperrungen und Startgrafiken an denselben Stellen (Python-Liste um den Start von 1001: XO_TRACKBARRIERA in 2604, 2611, 2612, 2616, 2617). Das Spiel lädt nur 2600 und die Immer-Liste der Strecke: BuildWantedSet 0x444b50 nimmt fest {2500, 2400, 2600, 2499} (Wörter bei 0x444b6e..0x444b83, track.md Flow 3) und die Zeile aus 0x34154. Für 1001 ist das nur 2601 (Test `world_track_stream_1001`). Gezeichnet werden alle geladenen 26xx (0x446400, `mov eax, 0xa28` bis `cmp eax, 0xa8c`).

Fehlende Texturen: Von 1.398 Textur-Hashes der Solids in STREAML1RA fehlen 24 in der Datei. 19 davon liegen in GLOBALB, INGAMEB oder TEX1001TRACK.BIN (Himmel SKY_OVERCASTA und SKY_OVERCASTA_CAP). Die Stadt lädt diese Dateien jetzt mit. Für 1001 bleiben 3 übrig, siehe "Offen".

### 3. Sektionen je Kameraposition (V)

- Ein Block (Zeile 0x34107, 0x38 Byte: +0 Name, +8 s16 id, +0xa Vorladen, +0x10 Dateiindex, +0x14 Offset, +0x18 Größe) ist eine lückenlose Chunk-Folge: Texturpakete, Solid-Pakete und keine, eine oder (2499) 85 Sektionen. Test `world_stream_blocks_1001`: 400 Blöcke kacheln, zusammen genau die 423 Sektionen von STREAML1RA, Sektions-ids eindeutig.
- Dateiindex 1 = `TRACKS\STREAM%s.BUN`, 2 = `TRACKS\STREAM%s_%d.BUN` (Formatstrings 0x6c9b88 und 0x6c9b70, gebaut in 0x4496a0, an StreamSections__SetTrack 0x4445c0 als Namensplätze +0x54 und +0x94). Die Region steht in der Streckentabelle 0x34201 bei +0x40 ("L1RA"), die Strecken-id bei +0x6c (0x4496a0 liest `[0x73616c]+0x40` und `+0x6c`). Für 1001 liegen alle Blöcke in Datei 1; für 1201 liegt der Texturblock 2500 in `STREAML1RB_1201.BUN`.
- Zeichenliste (StreamBoundaries__BuildDrawList 0x446400): die Kameraposition (Kameramatrix +0x40) wird mit StreamBoundaries__FindContaining 0x446fd0 gegen die Sichtlisten-Zeilen geprüft (Liste `+0x10`, deren Polygon über die id aus 0x34151 kommt, 0x446db0). Treffer: alle geladenen 2600..2699, dann die geladenen ids der Sichtliste. Kein Treffer: alle geladenen mit `id % 100 < 10`. Höchstens 0x80 Einträge (Puffer in 0x4465b0).
- Ergebnis am Start von 1001: Grenzpolygon 704, 31 von 407 Sektionen (Test `world_section_selection_1001`).

### 4. Ansichtsflags und Detailstufe (V)

- Ansichtsflags setzt 0x53e290: immer 0x10, Spieleransichten (Typ 1, 2) 0x02, vorwärts (`[0x78a2fc]` TrackDirection == 0) 0x08, rückwärts 0x04; Spiegelansichten 0x800 bekommen 0x40, 0x1000 bekommen 0x20. Spieleransicht vorwärts = 0x1a.
- Section__DrawPlacement 0x445ec0 zeichnet nur bei `(u8)(Ansicht & (Platzierung ^ 0x60)) == 0` (0x445eda..0x445eeb). Folgen: Platzierungen 0x42 (Spiegelkopien der Ampeln unter der Straße, z 59 statt 70) und 0x08 (Startgrafik rückwärts) sind in der Spieleransicht verborgen, 0x10 immer.
- Projizierte Größe 0x445e10 (Disassemblat): r = Slotradius (+0x44) + 4.0 (`[0x6b780c]`), v = Platzierung +0x10 minus Auge (Ansicht +0xa0), Blickrichtung Ansicht +0xb0. `dot(v, vorn) < -r` ergibt 0; sonst d = |v| - r und Größe = F bei d <= r, sonst F * r / d, abgeschnitten (`_ftol`). F = Ansicht +0xc0 = halbe Bildbreite (`[0x701034] >> 1`) durch tan des halben Öffnungswinkels (0x40dcb0, kopiert in 0x446620). Mit D3D-Projektion: `proj._11 * Breite / 2`.
- Stufenwahl: Größe <= 1 nichts (0x445f4e), sonst erste Stufe i = 0..3 mit Schwelle (+0x18 + 2i) <= Größe und vorhandenem Solid. Stufe 4 und 5 nur für Ansichten 0x800 und 0x1000. 4.298 von 6.573 Slots haben eine einzige Stufe ab 16 Bildpunkten.
- Flag 0x200: keine Matrix (Weltkoordinaten). Die Größe misst trotzdem ab +0x10, das ist dort (0, 0, 0); diese Slots haben Radius 10.000 oder einen Radius, der den Abstand zum Ursprung abdeckt.

### 5. Himmel und Nebel (V, Zeichnen in der Spieleransicht I)

- Der Sektionslader 0x4457c0 löst die Slot-Hashes 0xbe43edbb ("SKYDOME") und 0x72923c81 ("SKYDOME_ENVMAP") nicht auf (0x44590b, 0x445917). FUN_005715d0 holt das Solid und übernimmt die Matrix seiner Platzierung (Sections__FindSectionBySolid, Placement__UnpackMatrix). Die Kuppel steht in Sektion 2600 bei (-692, 2132, 0), Radius 6.256 m (V, Daten).
- Dass die Kuppel der Kamera nicht folgt, ist I: im Dekompilat ist außer 0x5715d0 und dem Zurücksetzen in 0x5716b0 kein weiterer Schreiber der Matrizen 0x73c1e0/0x73c220 gefunden. Die Suche geht nur über feste Adressen, Schreibzugriffe über Zeiger sieht sie nicht. Außerdem passen die Adressen bei der Anmeldung (Halter 0x73c1b8, Matrix 0x73c210) nicht genau zu denen beim Zeichnen (0x73c1b0/0x73c1e0, 0x73c1c8/0x73c220).
- Gezeichnet wird sie hier zuerst, ohne Tiefentest, mit eigener Projektion (fern 20.000 m). Ob das Spiel sie in der Spieleransicht zeichnet, hängt in CarOverlays_QueueByView 0x571870 an `[0x6eef60]` (I).
- Löschfarbe schwarz: RenderFrame 0x40a76a ruft Clear(0, 0, 7, esi = 0, 1.0, 0) (esi ist bei 0x40a6d7 auf 0 gesetzt).
- Nebel gibt es im PC-Spiel nicht: einziges FOGENABLE ist 0 in 0x408bb0 (render_pc.md Punkt 2). TrackSkyInfo 0x34202 (GLOBALB) hat für PARKLAND (Hash 0xb05e7f4c, Streckentabelle +0x74) nur zweimal den Vektor (-3900, 650, 1300) und keine Farben.

### 6. Culling und Spiegelung (V)

- Alle Techniken in `world.efx`, `worldreflect.efx`, `worldheadlight.efx` setzen `CullMode = NONE`; 0x40f3d0 setzt CULL nur für den Auto-Effekt (2 für gemischte, 1 sonst). Die Stadt wird also ohne Rückseiten-Culling gezeichnet, "richtig herum" heißt hier: gar nicht.
- Das Bild war spiegelverkehrt: SGN_SPEEDLIMIT45 erschien mit `Mat4::look_at` gespiegelt (`world_render-1001-schild45-gespiegelt-mit-look_at.png`). Die Welt ist rechtshändig mit z oben, `look_at` legt aber x = up x vorn (zeigt nach links). `world_view_matrix` baut die Basis mit x = vorn x up (rechts); das Schild liest sich dann richtig (`world_render-1001-schild45-nicht-gespiegelt.png`, Texturvergleich mit dem dekodierten SGN_SPEEDLIMIT45).

### 7. Zweite Textur der Weltdraws ist kein Lightmap (V)

`census/car_draw_census.txt` zählt bei den Weltdraws genau eine verschiedene tex1. Die Gruppen haben nur einen Texturslot (+0x1c). Die zweite Textur ist die Scheinwerferprojektion aus `worldheadlight.efx` (HeadlightTex, HeadlightClipTex, Slot 1 per Ersatztabelle 0x706818 bei Scheinwerfer-Option `[0x700e80]`, render_pc.md). Bei drei Texturen kommt die Spiegelung aus `worldheadlightreflect.efx` hinzu. Lightmaps gibt es nicht, das Licht ist in die Vertexfarbe gebacken.

### 8. Vertexformat 60 Byte (V)

146 Solids in STREAML1RA (CROWD_*, FLAG_GIRL_*, FLAG_BOY_*) mit Mesh-Flags 0x4081. Bit 0x01 wählt über die Tabelle 0x701440 Slot 4 = `worldbone.efx` (Mesh_FixupGroups 0x40c890). Dessen VS_INPUT: position, normal, color, texcoord, blendweight, blendindices. In den Daten: 3 x f32 Position, 3 x f32 Normale, D3DCOLOR, 2 x f32 UV, 3 x f32 Gewichte (1/0/0 oder 0.5/0.5/0), 3 x f32 Knochenindizes. Gezeichnet über eine Vertexdeklaration mit den ersten 36 Byte.

## Offen

- **Nachladen und Verdrängen**: Alle Blöcke der Strecke werden beim Erzeugen geladen, keine Verdrängung, kein asynchrones Lesen. Gewählt wird nur, was gezeichnet wird. `wanted_sections` bildet BuildWantedSet 0x444b50 nach und ist für echtes Streaming vorbereitet. TextureCache kann nichts entfernen; für Verdrängung bräuchte die Stadt eigene Texturen je Block.
- **Hüllbaum 0x34104** (Section__WalkBvh 0x446140) wird nicht benutzt. Jede Platzierung wird einzeln mit ihrem Quader getestet. Das Ergebnis ist gleich, nur langsamer.
- Gruppenquader mit Gruppenflag Bit 0 (0x40c910) werden nicht getestet.
- UV-Verschiebung (+0x52) und Texturanimationen (0xb0300100) fehlen.
- Spiegelung der Straße (`worldreflect.efx`, 320 x 240) und Scheinwerfer (`worldheadlight.efx`) fehlen. Ohne Spiegelung zeichnet auch das Spiel die Straße mit `world.efx` (Ersatztabelle 0x706898).
- Zuschauer und Fahnenmädchen stehen in Ruhehaltung ohne Animation. Sie sind mit dem festen Licht beleuchtet statt mit Kugelflächenfunktionen.
- Qualitätsmodi `[0x736128]` 1 und 2 (andere Stufenwahl in 0x445ec0) und Ansichtsflag 0x01 (`gViewCountKind` 3/4) sind nicht umgesetzt. Flag 0x100 (z + 2.0 in Ansichten 10..15) fehlt ebenfalls.
- Fehlende Texturen 1001: 0x74cfb820 und 0x828dcf0b stehen in keiner Datei der Spieldatenkopie, 0x2f93d9e1 (OBJ_CONTAINER_TOPS) nur in `STREAML1RE_1207.BUN`. 1201: 60 Hashes fehlen, sie liegen in `STREAML1RB_1206/1214.BUN` oder STREAML1RA. Vermutlich sind diese Modelle von der Dragstrecke aus nicht zu sehen (U, nicht geprüft).
- `STREAML1RA_1001.BUN` bis `_1109.BUN` sind in der Kopie 0 Byte groß. Für 1001 verweist keine Zeile auf Datei 2 (Test: 400 Blöcke in Datei 1), sie wird nicht gebraucht.
- `height_near` ist eine Schätzung aus Quadern. Sie gilt, bis die Kollision (GroundSource) da ist.
- Die alte Schnittstelle ohne Strecke kennt keine Grenzpolygone und zeichnet alle Sektionen außer 2601..2699.
- Stufenwahl und Sichtpyramide hängen an der echten Bildbreite. Bei 1024 Bildpunkten zeigt die Stadt mehr Details als das Original bei 640 oder 800 (Resolution_ApplyIndex 0x408760).

## Integrationsnotiz für app/main.cpp

1. Stadt mit Strecke laden statt mit fester Datei:

```cpp
#include "scene/world_view.h"
// ...
if (opt.mode == "track") {
    const int track_id = std::atoi(opt.track.c_str());
    city = std::make_unique<City>(d3d, textures, opt.data_dir, track_id);  // lädt auch GLOBALB, INGAMEB, TEX<id>TRACK
    // Route und Startposition wie bisher; city->height_near(start) liefert die Straßenoberkante.
}
```

2. Bild: schwarz löschen, Blickmatrix ohne Spiegelung, eigene Ansicht übergeben:

```cpp
if (!device.begin_frame(city ? City::clear_color() : D3DCOLOR_XRGB(30, 34, 44))) { Sleep(50); continue; }
setup_fixed_function(d3d);
if (city) {
    camera.update(window, dt);
    CityView cv;
    cv.eye = camera.position;
    cv.forward = camera.forward();
    cv.view = world_view_matrix(camera.position, camera.position + camera.forward());
    cv.projection = Mat4::perspective(0.9f, float(device.width()) / float(device.height()), 0.5f, 3000.0f);
    cv.viewport_width = float(device.width());
    cv.flags = player_view_flags(false);          // Rückwärtsrennen: true
    city->draw(d3d, textures, cv);                // setzt VIEW/PROJECTION aus cv, danach ZWRITE/Mischen/Alphatest zurück
}
for (const auto& m : car) m->draw(d3d, textures, car_world);
```

3. Spiegelung grundsätzlich beheben (nicht mein Paket): `FreeCamera::view()` und die Kreiskamera im Automodus nutzen `Mat4::look_at` und sind spiegelverkehrt. Entweder dort `world_view_matrix` verwenden oder in `core/math.h` `Mat4::look_at` für die Z-oben-Welt ändern: `Vec3 x = normalize(cross(z, up));` statt `cross(up, z)`, `y = cross(x, z)` statt `cross(z, x)`. Das ist dieselbe Matrix wie `world_view_matrix`, die ihre Basis selbst baut und von `look_at` nicht abhängt (Test `world_view_rules`: Punkt rechts vom Betrachter hat Ansichts-x > 0).

4. Die Fernebene 1500 m von main.cpp schneidet Hochhäuser ab. Die Stufenwahl verwirft ohnehin, was zu klein ist; 3000 m reichen für L1RA (Annahme, der Wert des Spiels ist nicht nachgelesen). Der Himmel hat seine eigene Projektion.

5. Wünschenswert für später, aber nicht nötig: `SceneryModelSlot` in `assets/scenery.h` um die Schwellen (+0x18) erweitern. Dann kann `assets/scenery_lod.*` entfallen.
