# Modul car_visual: Serienauto aus der Teile-Datenbank

Stand Runde 2: Die Darstellung (Shader, Licht, Glanz, Spiegelung, Lackhaut, Schatten, Radstellung) steht jetzt in `module-car_render.md`. Überholt sind hier der Punkt "Licht und Glanz in der festen Pipeline" unter "Vermutet", die Lackhaut ohne GLOSS-Alpha und "Rad-Drehung und Lenkeinschlag: die Radmatrizen sind statisch".

Ersetzt die KIT00-Heuristik in `app/main.cpp` (Namensfilter `<AUTO>_KIT00_*_A`, weiße Karosserie, keine Räder) durch ein Auto, das so zusammengesetzt wird wie in Speed.exe: Teile je Slot aus der Teile-Datenbank in GLOBALB.BUN, Räder an den Radpositionen aus CarTypeInfo, Auspuff und Kennzeichen an den Markern der Solids, Lack aus dem Lackteil, Fenster und Lichter über die Texturumleitung des Spiels.

Quellen: Caliko06-Klon (Commit `78f6fc3`): `docs/re/car_assets.md`, `garage.md`, `tuning.md`, `assets.md`, `render_pc.md`, `docs/flare_re.md`, `tools/re/carinfo.py`, Dekompilat `census/ghidra/decomp_0x54c000_0x5f1800.c` (CarRenderInfo) und `decomp_0x401000_0x4a6800.c` (Render-Queue). Einzelne Konstanten aus dem Speicherabbild von Speed.exe (der eigenen Installation, nur gelesen).

## Was geht

- Alle 35 Autos aus CarTypeInfo bauen ohne Lücke: 20 Tuner und 15 Verkehrsautos, je Karosserie, vier Räder, alle Texturen nach der Umleitung vorhanden (Test `car_assemble_all`).
- Tuner: Grundteil, Stoßstangen, Spiegel, Karosserie, Dach, Haube, Kofferraum, Schweller, Spoiler, Motorraum, Scheinwerfer, Rücklichter, Auspuff an den Auspuffmarkern, Kennzeichen am Kennzeichenmarker, Serienrad aus der eigenen GEOMETRY.BIN.
- Lackfarbe aus einem Lackteil (Slot 30), Standard `GLOSS_L1_COLOR05` (Rot). Für `<AUTO>_SKIN1` wird eine Lackhaut `<AUTO>_SKIN1_<LACK>` erzeugt (Lackfarbe, darüber `<AUTO>_DOORLINE`) und der Schlüssel darauf umgeleitet; so färben sich zwei gleiche Autos mit verschiedenem Lack nicht gegenseitig um (Test `car_two_paints`).
- Fenster (`WINDOW`), Fahrerfigur (`DRIVER_MALE`), Scheinwerfer `_ON`, Rücklichter `_OFF` oder `_ON` beim Bremsen.
- Durchsichtige Gruppen (Fenster, Scheinwerferglas, Abziehbilder) in einem zweiten Durchgang mit Alphablending, 1-Bit-Alpha (Rad-Rückwand) ausgestanzt.
- Felgen aus `Cars/WHEELS` statt Serienrad, z. B. `BBS_STYLE01_17_23`.
- Verkehrsautos mit Haut `<AUTO>_SKIN1..8` aus `Cars/TEXTURES.BIN`.
- Detailstufen A bis D (Spiegel nur bis B wie im Spiel).

Bilder (Testlauf `car_model_screenshots`, 1024x768, Entwicklungsrechner): `car_model-RX7.png` (Serie, Rot), `car_model-SKYLINE.png` (Blau, Heck mit Auspuff und Kennzeichen "UNDRGND"), `car_model-GOLF.png` (Gelb, BBS-Felgen aus Cars/WHEELS), `car_model-TAXI.png` (Verkehrsauto).

## Dateien und API

| Datei | Inhalt |
|---|---|
| `engine/assets/car_parts.h/.cpp` | `CarPartDatabase` (0x80034602), `load_car_types` (0x34600), `load_materials` (0x135200), `CarSlot`, Attributschlüssel `car_attr::*` |
| `engine/assets/car_livery.h/.cpp` | `car_decal_textures`, `car_vinyl_layers`: Aufkleber und Vinyls aus den gewählten Teilen |
| `engine/assets/solid_markers.h/.cpp` | `load_solid_markers`: Marker 0x13401a je Solid, Markernamen `marker_hash::*` |
| `engine/assets/texture_flags.h/.cpp` | `load_texture_alpha`: TPK-Record +0x55 und +0x56 je Texturhash |
| `engine/gfx/surface_look.h` | `SurfaceLook`: Aussehen einer Mesh-Gruppe ohne D3D-Typen |
| `engine/gfx/car_mesh.h/.cpp` | `CarMesh` (VB/IB eines Auto-Solids, je Gruppe eigenes Aussehen), `begin_car_pass`, `end_car_pass` |
| `engine/scene/car_model.h/.cpp` | `CarCatalog`, `CarOptions`, `assemble_car` (nur CPU), `CarModel` (GPU, zeichnen) |
| `tests/test_car_model.cpp` | Leser gegen GLOBALB, Zusammenbau aller Autos, Bilder mit `NFSU_CAR_SHOTS=<ordner>` |

```cpp
CarCatalog catalog(data_dir);                 // GLOBALB.BUN + Cars/TEXTURES.BIN, einmal
catalog.upload_textures(textures);            // geteilte Texturen, einmal je TextureCache
CarOptions o;                                 // lod 0..3, paint, rim, brake_lights, traffic_skin
CarAssembly a = assemble_car(catalog, "RX7", o);  // ohne Gerät: Solids, Platzierung, Aussehen je Gruppe
CarModel car(device, textures, a);            // lädt die Autotexturen und baut die Puffer
car.draw(device, textures, world);            // erst undurchsichtig, dann durchsichtig; Zustände danach zurück
car.ground_offset();                          // Ursprung liegt so weit über dem Boden
```

`CarAssembly::problems` nennt fehlende Teileordner oder Marker, `absent_parts` Teile, deren Solid in keiner Datei steht (dann zeichnet auch das Spiel nichts), `missing_textures` Texturhashes, die nach der Umleitung in keinem Paket liegen. Alles drei ist für alle 35 Autos leer bis auf `absent_parts` (Serienspoiler vieler Autos, Kofferraum SKYLINE).

### Texturen ohne Datei (Karte 3495)

Bei den Preset-Autos der Karrieregegner (`FrontB` 0x30220) bleiben dagegen Hashes übrig, die in keiner Datei der Installation stehen. Vorher zeichnete die Engine sie deckend weiß, zu sehen als helle Rechtecke auf Haube, Türen und Scheiben.

- **Regel (V).** Das Spiel reiht eine Gruppe mit DEFAULTALPHA nicht ein (`0x40c910`, siehe `module-world_render.md`, "Fehlende Texturen"). Vorher tauscht `0x53f540` die Records der Solid-Texturtabelle nach der Ersatztabelle des Autos aus. `CarMesh::draw` lässt solche Gruppen aus (`TextureCache::drawable`).
- **Aufkleberplätze (V).** `DUMMY_DECAL1..8` auf den Teilen der Slots 19..29. `CarRenderInfo::UpdateDecalTextures 0x56c3d0` (Name: Caliko06 `census/names.tsv`) setzt für alle zuerst DEFAULTALPHA ein und trägt danach die gewählten Aufkleber ein (nächster Abschnitt). Leere Plätze sind also auch im Original unsichtbar.
- **`GLOBAL_SKIN1` (V).** Motorteile (NEON, SUPRA). `0x580b00` gibt dafür dieselbe Haut wie für `<AUTO>_SKIN1` (`0x580c67..0x580c73`, Ersatztabelle `0x56a6bd`), der Nachbau leitet sie genauso um.
- **Zwei Lichtschlüssel (I).** `CIVIC_KIT00_BRAKELIGHT_RIGHT` (0xd563656d, Spoiler) und 0x21551b25 (`S2000_KIT06_FRONT_BUMPER_A`) bleiben ohne Ersatz und werden ausgelassen. Ob die Ersatztabelle des Spiels sie bei gewechselten Lichtteilen abdeckt, ist nicht nachgelesen.
- **Schatten (V).** `0x56ac62` sucht `<AUTO>_SHADOWIG`/`_SHADOWFE` ohne DEFAULTALPHA-Rückfall, `0x56f22f` lässt den Schatten bei 0 aus. Betrifft nur Verkehrsautos, denen eine der beiden Texturen fehlt.

Prüfung: Test `car_preset_textures`. Serienautos und die Menüszene hatten keine weißen Flächen.

### Aufkleber und Vinyls (Karte 3498)

Beides steht in den Preset-Paaren: Aufkleberflächen in den Slots 19..29, die Marke je Platz in 59..114 (7 Zonen zu 8), Vinyls in 31..34 mit vier Farben je Ebene in 42..57. Leser: `engine/assets/car_livery.h`.

**Aufkleber (V)**
- Zonen 0..6: Haube, Frontscheibe, Heckscheibe, linke und rechte Tür, linkes und rechtes Seitenteil. Das Solid eines Slots 19..25 nutzt Zone Slot - 19, die Breitbauflächen 26..29 nutzen Zone Slot - 23 (CarRenderInfo 0x56a130, je Zone eigene Ersatztabelle).
- Eine Zone zählt, wenn in Slot 19 + Zone ein Teil mit SIZE und SHAPE steckt, die Haube nur mit Haubenteil (0x56c3d0).
- Textur = Attribut NAME des Markenteils (Typ 58), mit `_SQUARE`, `_RECT` oder `_WIDE` (nach SHAPE der Fläche) weitergehasht. Alle liegen in `Cars/TEXTURES.BIN`.
- `PresetRide::ApplyToRide 0x4b26f0` setzt Slot 19 nie ein (`cmp ebx, 0x13` bei 0x4b2a4b). Gegner haben deshalb auch im Original keine Haubenaufkleber, obwohl 59..66 belegt sind.
- Neun Marken-Hashes der Presets stehen in keinem Teil und keiner Textur (41 Plätze, vermutlich gestrichene Sponsoren): dort bleibt Lack.

**Vinyls (V)**
- Das Vinylteil (Typ 31) findet das Spiel über das Attribut TEXTURE_NAME (0x4bc790). Textur `<AUTO>_<TEXTURE>` aus `Cars/<AUTO>/VINYLS.BIN`, Maske mit `_MASK`; TEXTURE ist ein Offset in den Namenspool. Entpackt werden nur die gebrauchten Texturen.
- Dasselbe Teil in zwei Ebenen zählt nur einmal. Ebenen liegen unter der Türlinie (CompositeSkin 0x5a9ce0).
- Mit REMAP sind R, G, B der Textur die Anteile der drei ersten Farben (Teile vom Typ 30, ARGB wie die Grundfarbe), Alpha ist der größte Beitrag (0x5a8640). Leerer Farbplatz: reines Rot, Grün oder Blau.

**Breitbau (V)** `RideInfo::UpdatePartsEnabled 0x57ea80` schaltet mit Slot 6 die Stoßstangen, Karosserie, Schweller und die Flächen 22..25 ab und 26..29 an, ohne Breitbau sind 26..29 aus. Render und die Markersuche beachten das, der Nachbau jetzt auch. Das Spiel überschreibt 26..29 dabei mit den Teilen `<AUTO>_WIDE<n>_DECAL_<Fläche>_RECT_MEDIUM` (n = Unterindex des Breitbaus). Bei allen 29 Breitbau-Presets sind das genau die Teile, die im Preset stehen (geprüft, 116 von 116), daher nicht nachgebaut.

Prüfung: Tests `car_preset_decals`, `car_skin_vinyl_blend`; Bilder mit `NFSU_PRESET_SHOTS=<ordner>` (`car_preset_screenshots`).

**Endrohre (nebenbei gefunden):** 108 Presets tragen in Slot 15 ein Endrohr aus `Cars/EXHAUST` (Pseudo-Auto wie WHEELS). Der Ordner fehlte in der Liste der geteilten Teileordner, die Rohre wurden nicht gezeichnet.

### Lack ohne Teil (Karte 3505)

Zwölf Presets nennen in Slot 30 einen Hash, den kein Teil hat: NEON, 206, MIATA, CIVIC, RSX, 240SX, CELICA, ECLIPSE, INTEGRA und 350Z als `<AUTO>_BASE`, dazu UG_RSX und UG_FOCUS. Keine der 313 Gegnerzeilen und kein vorgegebenes Spielerauto nutzt eines davon, im laufenden Nachbau war also nichts zu sehen. Vorher blieb das Vorgaberot GLOSS_L1_COLOR05 stehen.

- **Slot 30 (V).** `0x57d160` leert zuerst alle 120 Slots, `ApplyToRide` schreibt dann das Suchergebnis von `0x57ce10` hinein (`0x4b2a2e..0x4b2a5d`), hier also 0.
- **Keine Lackhaut (V).** CompositeSkin kehrt ohne Slot 30 um (`0x5a9d27..0x5a9d34`): keine Grundfarbe, keine Vinyls, keine Türlinie.
- **Textur (V).** `<AUTO>_SKIN1` und `GLOBAL_SKIN1` werden trotzdem auf die Puffertextur des Autos `RideInfo+0x444` umgeleitet (`0x580c37..0x580c73`). Das ist `DUMMY_SKIN<n>` aus `Cars/TEXTURES.BIN` (`0x4ac184`, `0x4b3d0a`).
- **Material (V).** CARSKIN wird zum Material `DEFAULT` (`0x56b4f5..0x56b568`).
- **Inhalt der Puffertextur (Annahme).** `DUMMY_SKIN1..4` sind in der Datei gleich: 512x512, schwarz mit Alpha 0xbf, unten rechts einige bunte Testpixel. Der Nachbau zeigt diesen Stand: die Autos sind schwarz, Teile mit UVs in der Ecke bunt (grüner Spoiler an UG_RSX). Im Spiel teilen sich nacheinander geladene Autos den Puffer. Wurde vorher eine Haut hineingesetzt, bleibt die vermutlich stehen.

Prüfung: Test `career_presets_without_paint`.

### Lack ohne Material (Karte 3499)

Von den 20 Presets `<AUTO>_BASE` ließen sich acht nicht zusammenbauen. Diese (FOCUS, GOLF, LANCER, SENTRA, SUPRA, S2000, SKYLINE, RX7) tragen als Lackteil eine Vinylfarbe `VINYL_L*_COLOR*`, die kein Materialattribut hat; vorher brach der Zusammenbau ab.

- **Regel (V).** CarRenderInfo 0x56a130 (um 0x56b528) liest 0x6ba02c05 vom Lackteil, sonst 0, und sucht das Material in der Liste. Scheitert die Suche, gilt der Record hinter 0x6f3df0. Im Speicherabbild ist das das Material `DEFAULT` (0x2c420d64, aus GLOBALB 0x135200).
- Die Grundfarbe kommt weiter aus RED/GREEN/BLUE/GLOSS des Teils.

Prüfung: Test `career_all_presets_assemble` (183 Presets, die eine Zeile ohne Auto ausgenommen).

## Belegte Formatfakten

| Fakt | Beleg |
|---|---|
| Teile-DB: Container 0x80034602 mit 0x34603 Kopf (+0x10 Teilezahl 4537, +0x18 Attributzahl 8113), 0x34604 Records, 0x34605 Attribute (8 Byte), 0x34606 Namen; Daten ohne Ausrichtung ab Nutzdatenbeginn | carinfo.py `parts()`, assets.md, Test `car_part_database` |
| Record 0x30 Byte: +0 Namensoffset, +4 Autohash, +8 Teilehash, +0xc Marke, +0x10 Slot, +0x11 Stufe, +0x12 Unterindex, +0x14 erster Attributindex, +0x1c Attributzahl (u16), +0x20..+0x2c Solid-Hash LOD A..D | car_assets.md Abschnitt 2, carinfo.py |
| Serienteil = Autohash, Slot, Stufe 0, Unterindex 0; genau einer je Slot bei allen 35 Autos | Daten, Test (wirft bei Doppelten) |
| Fehlt LOD A, nimmt das Spiel LOD B | CarRenderInfo 0x56a130 (CarPart+0x24) |
| Geteilte Teile haben einen Pseudo-Autohash: `WHEELS` (Felgen), `PLATES` (Kennzeichen), `BRAKES` (Bremsen) | bStringHash der Ordnernamen = Autohash der Records |
| Attribute: 0x6ba02c05 Material, 0xe80a3b62 Slot ausblenden, `TEXTURE_NAME`, `INNER_RADIUS`/`OUTER_RADIUS` (Zoll), `RED`/`GREEN`/`BLUE` | car_assets.md, 0x580b00, 0x56a130, GetPartColor 0x4d77a0 |
| CarTypeInfo: Chunk 0x34600, Daten 16-Byte-ausgerichtet, 35 Records zu 0xc90; +0 Name, +0x40 Geometriepfad, +0xc0 Hersteller, +0xc54 Nutzung (0 Tuner, 2 Verkehr) | tuning.md Abschnitt 1, Lader 0x57c8b0, Test `car_type_info` |
| Rad i (0x30 Byte ab CarTypeInfo+0x120): +0 Nabe, +0x10 Radius, +0x14 Breite, +0x1c Spur, +0x20 Spur mit Breitbau; Reihenfolge vorn links, vorn rechts, hinten rechts, hinten links | 0x56a130 liest RideInfo+0x70/+0xa0/+0xd0/+0x100, FUN_0056c250 liest +0x134/+0x13c/+0x140; RX7-Radius 0.3157 = Rad-Solid ±0.315 |
| Rad im Bild: y-Skalierung Breite / 0.184, Verschiebung -Breite * 0.5, Radmitte bei Spur - Vorzeichen * Breite / 2 (RX7: Außenkante ±0.86) | Render 0x56dc30, Dekompilat ab Zeile 25068; Konstanten 0x6f1ccc = 0.184, 0x6f1cc8 = 0.5 aus dem Abbild |
| Rad-Solid: Felgenseite bei y = 0, Rückwand (PLAINNOTHING, TIREBACK) bei y = max | Gruppen-Hüllquader RX7_KIT00_WHEEL_A, TAXI_TIRE_FRONT_A, BBS_STYLE01_17_23_A |
| Material 0x135200, 160 Byte: Hash +0xc, Name +0x14; Shaderkonstanten nach 0x40fae0 (DiffuseMin = rgb(+0x34) * +0x30 usw.), 139 Materialien | car_assets.md Abschnitt 3, Test `car_materials` |
| Render ersetzt CARSKIN (0xd6d6080a) durch das Lackmaterial aus Slot 30 und WINDSHIELD (0x471a1dca) durch die Tönung aus Slot 115 | car_assets.md Abschnitt 3, Render 0x56dc30 |
| Slots 0..0x1d sind Geometrie; 0xf..0x12 zeichnet Render nicht im Slot-Durchlauf (Auspuff, Bremse, Rad, Kennzeichen), Spiegel 3/4 nur bis LOD B | Render 0x56dc30 (switch über 0..0x1d) |
| Marker 0x13401a: 0x50 Byte, +0 Namenshash, +0x10 Matrix (Translation +0x40); bis zu 8 Byte Füllung davor | assets.md, FUN_0056cc40, Daten (Größe = n * 0x50 oder + 8) |
| Auspuffmarker `EXHAUST`, `LEFT_/RIGHT_/CENTRE_EXHAUST`, `EXHAUST_LEFT/RIGHT` hängen Slot 15 an, `REAR_LICENSE_PLATE`, `LICENSE_PLATE_REAR` Slot 18; gelesen aus den LOD-A-Solids der Slots | 0x56a130 (Listen obj+0x67c und obj+0x704), Render 0x56dc30 (Slot-Einträge obj+0x503*4, +0x54b*4) |
| Texturumleitung: Fenster `WINDOW_FRONT/REAR/LEFT_FRONT/LEFT_REAR/RIGHT_FRONT/RIGHT_REAR` -> `WINDOW` (Schaden 0), sechs weitere Schlüssel -> `WINDOW2`, `DRIVER` -> `DRIVER_MALE` | 0x56a130 (Schlüssel), FUN_0056ca60 mit Tabellen 0x6f1b48/0x6f1b58 aus dem Abbild |
| Lichter: Basis = Hashwert `TEXTURE_NAME` des Licht-Teils (sonst `<AUTO>_HEADLIGHT`/`_BRAKELIGHT`), Suffix mit der Basis als Startwert gehasht; `_LEFT/_RIGHT` -> `_ON`, `_GLASS_*` -> `_GLASS_ON`; Rücklichter `_OFF`, beim Bremsen `_ON`, `_CENTRE` immer `_OFF` | GetUsedCarTextureInfo 0x580b00, FUN_0056cae0; Test: `string_hash("_LEFT", 0xdbbcdf30) == 0x3679d0ba` (Schlüssel im RX7-Solid) |
| TPK-Record +0x56 != 0: Alphablending, kein Tiefenschreiben | 0x40c910 und 0x40f3d0 lesen das Byte am Texturobjekt |
| Spielwelt ist rechtshändig: x vorn, y links (Marker `LEFT_HEADLIGHT` bei y = +0.58), z oben | Marker RX7, Bild TAXI (Schrift lesbar erst mit gespiegelter Bild-x-Achse) |

## Abweichungen vom Auftragstext

- Radpositionen kommen nicht aus Markern: keine Autodatei hat Radmarker. Die Marker des Grundteils sind Spiegel und Fenster (`LEFT_SIDE_MIRROR`, `REAR_WINDOW`, ...), das Rad-Solid trägt nur `MARKER_BRAKE`. Die Positionen stehen in CarTypeInfo (Nabe, Breite, Spur), so wie CarRenderInfo 0x56a130 und FUN_0056c250 sie lesen. Marker werden für Auspuff und Kennzeichen benutzt.
- Serienräder liegen in der GEOMETRY.BIN des Autos (`RX7_KIT00_WHEEL_A`, `TAXI_TIRE_FRONT_A`); die Teile-DB verweist dorthin. Cars/WHEELS enthält die Zubehörfelgen und wird nur über `CarOptions::rim` geladen.
- Der Farbton kommt nicht aus dem Material: die Lackmaterialien (z. B. REGPAINTRED) haben fast weiße Diffusfarben und bestimmen nur die Schattierung. Der Farbton steht in den Attributen RED/GREEN/BLUE des Lackteils und geht über die erzeugte Lackhaut ein.

## Vermutet (im Code als Annahme markiert)

- Lackhaut: Lackfarbe aus RED/GREEN/BLUE (die liest belegt nur der Farbwähler GetPartColor 0x4d77a0), darüber `<AUTO>_DOORLINE` mit dessen Alpha. Wie das Spiel `<AUTO>_SKIN1` wirklich zusammensetzt, ist bei Caliko06 offen (car_assets.md Abschnitt 5).
- TPK-Record +0x55 = 1 bedeutet Ausstanzen (79 Texturen, z. B. `RX7_TIRE` als DXT1 mit 1-Bit-Alpha). Ohne Alphatest stehen die Ecken der Rad-Rückwand als schwarze Quadrate unter dem Auto. Dass das Texturobjekt im Spiel der Record selbst ist (für +0x56), ist ebenso vermutet.
- Markerdrehung vor der Markermatrix: lokales +x auf Marker -z (FUN_0040ba40 dreht um y, Winkel nicht gelesen). Im Bild geprüft: Auspuffrohre zeigen ins Auto, Kennzeichen lesbar.
- Radposition x und z aus der Nabe, y aus der Spur. Im Spiel übergibt der Aufrufer von Render die Radmatrizen (param_5), deren Aufbau nicht gelesen ist.
- Kennzeichen `LICENSE PLATE STYLE01` (Pseudo-Auto PLATES) gilt als Serienteil der Tuner; Verkehrsautos haben keinen Kennzeichenmarker.
- Licht und Glanz in der festen Pipeline: Umgebung und Diffus = DiffuseMin + DiffuseRange / 2, Glanz und Spiegelung gedämpft (Faktoren 0.25 und 0.35 nach Sicht), Spiegelung als konstante Farbe mal Texturalpha statt Cubemap. car.efx rechnet mit Kugelflächenfunktionen und Cubemap.

## Offen

- Weltachsen in `app/main.cpp`: `Mat4::look_at` ist linkshändig wie D3DX, die Spielwelt rechtshändig. Ohne Spiegelung der Bild-x-Achse steht jedes Auto (und die Stadt) seitenverkehrt da. Der Bildtest spiegelt deshalb mit `look_at(...) * diag(-1, 1, 1, 1)`; Kamera und Hauptschleife gehören nicht zu diesem Paket.
- Lackhaut: Ebene Haube/Spoiler (Slots 35/36, kein Preset belegt sie) und die Türlinie `_DOORLINE_KIT`.
- Bremsscheiben (Slot 16, Cars/BRAKES) zeichnet Render in einem eigenen Raddurchlauf; Serienwagen haben erst mit Bremsen-Tuning ein Teil (garage.md, 0x5047d0), hier weggelassen.
- Felgenradius: Felgen aus Cars/WHEELS werden nicht skaliert. Die Garage bietet nur die Ausführung im Reifenmaß des Autos an (CarTypeInfo +0xdc, `module-garage.md`); `-rim` und Presets nehmen die genannte Felge.
- Slot ausblenden per Attribut (0xe80a3b62, RideInfo::UpdatePartsEnabled 0x57ea80): in den Daten nur Hauben, die den Haubenaufkleber ausblenden, daher nicht umgesetzt.
- Lichtschein (Flares) an den Lichtmarkern (flare_re.md, FUN_0056d8d0) und Schatten (`<AUTO>_SHADOWIG`) fehlen.
- Werte 2 und 6 des Blend-Bytes +0x56 (vermutlich andere Mischarten) werden wie 1 behandelt.
- Rad-Drehung und Lenkeinschlag: die Radmatrizen sind statisch.
- Verkehrsautos: der Nachbau ersetzt CARSKIN bei ihnen nicht. Ob ihr Slot 30 im Spiel leer ist (dann gälte auch dort `DEFAULT`), ist nicht nachgelesen.

## Integrationsnotiz für app/main.cpp

Ersetzt `is_stock_part`, den `car`-Vektor aus `Model` und das Laden von `Cars/<AUTO>/TEXTURES.BIN` (das macht jetzt `CarModel`):

```cpp
#include "scene/car_model.h"

// nach TextureCache textures(d3d);
CarCatalog car_catalog(opt.data_dir);
car_catalog.upload_textures(textures);
CarOptions car_options;                      // Serienteile; Lack/Felge z. B. aus -paint/-rim
// car_options.paint = "GLOSS_L1_COLOR03";   // Namen aus Slot 30: GLOSS_L1_COLOR01.., METAL_L2_COLOR01.., PEARL1_PAINT..
// car_options.rim = "BBS_STYLE01_17_23";    // Solidname einer Felge aus Cars/WHEELS ohne _A
const CarModel car(d3d, textures, assemble_car(car_catalog, opt.car, car_options));
// Mehrere Autos: einfach mehrere CarModel, Lackhäute haben je Lack einen eigenen Hash.

// Strecke: Ursprung des Autos liegt ground_offset() über dem Boden (RX7 0.196)
car_world.m[3][2] = start.z + car.ground_offset();

// je Bild, nach setup_fixed_function(d3d) und der Stadt:
car.draw(d3d, textures, car_world);
```

Im Kreismodus zielt die Kamera auf `{0, 0, 0.5f}`, das passt weiter (Dach RX7 bei z = 1.045). Für ein seitenrichtiges Bild die Sicht wie im Test spiegeln (siehe "Offen").

## Prüfen

```
pwsh -File tools/build.ps1                     # nfsu_test mit car_*-Fällen
$env:NFSU_CAR_SHOTS = "<ordner>"; .local/bin/nfsu_test.exe <spielverzeichnis> car_model_screenshots
```
