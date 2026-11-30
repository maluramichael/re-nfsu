# Modul validation: Massenprüfung und Offscreen-Rendering

Karte #3253, Paket "validation". `nfsu_validate.exe` lädt jede Chunk-Datei der Installation mit den vorhandenen Lesern, rendert jedes Auto und jede Strecke offscreen in PNG-Bilder, führt Szenario-Dateien aus und schreibt einen Bericht (`report.html` mit Bildergalerie, Befunden und Zahlen, dazu `report.json`). Mehrere Instanzen teilen sich die Arbeit über `--shard i/n`, `tools/validate.ps1` startet sie parallel und führt die Ergebnisse zusammen.

## Aufbau

| Ort | Inhalt |
|---|---|
| `engine/validation/records` | Ergebnisdatei: ein Satz je Zeile, Felder mit Tabulator, maskiert; `RecordWriter` spült nach jedem Satz |
| `engine/validation/inventory` | Chunk-Dateien, Autos, Strecken finden; `--shard i/n`; Strecke zu STREAM-Datei über 0x34108; Abgleich mit `filelist.txt` |
| `engine/validation/file_check` | Prüfung einer Datei: JDLZ, Chunk-Baum, Texturen, Solids, Sektionen, Route, Erwartungswerte aus Caliko06 |
| `engine/validation/scenario` | Szenario-Parser, `ScenarioRunner` mit Befehlstabelle, erzeugte Szenarien für Autos und Strecken |
| `engine/validation/png` | PNG-Schreiber (Deflate mit festen Huffman-Codes, Zeilenfilter), CRC32, Adler-32 |
| `engine/validation/report` | Bericht aus einer oder mehreren Ergebnisdateien, `to_json`, `to_html` |
| `validate/offscreen` | verstecktes Fenster, D3D9-Gerät, Zeichnen ohne Present, Bildpuffer auslesen |
| `validate/stage` | Bühne: Stadt (mit Cache je STREAM-Datei), Route, Auto, Kamera, ein Bild zeichnen |
| `validate/main.cpp` | Kommandozeile, Arbeitsplan, Szenario-Befehle, Ablauf, Bericht |
| `validate/scenarios/*.txt` | Beispielszenarien (Rennstart 1001, Sprint-Kamerafahrt 1102, Drag 1301) |
| `tools/validate.ps1` | n Instanzen parallel, Exitcodes als Befund, danach `--merge` |
| `tests/test_validation.cpp` | Ergebnisformat, Scheiben, Parser, PNG-Prüfsummen, Bestand, Dateiprüfung gegen echte Dateien |

Die D3D-freien Teile liegen unter `engine/validation`, damit `nfsu_test` sie ohne Änderung an `tests/CMakeLists.txt` erreicht. Nur `validate/` kennt D3D. `nfsu_validate.exe` kopiert sich per POST_BUILD selbst nach `.local/bin`, weil `tools/build.ps1` nur `nfsu.exe` und `nfsu_test.exe` kopiert. Geprüft mit `dumpbin`: Importe nur `d3d9.dll`, `KERNEL32.dll`, `USER32.dll`, Betriebssystem- und Subsystemversion 5.01, `/LARGEADDRESSAWARE`.

## Aufruf

```
pwsh -File tools/build.ps1                     # baut auch nfsu_validate.exe
pwsh -File tools/validate.ps1 [-Jobs 8]         # alles, parallel, Bericht nach .local/validate/report.html
.local/bin/nfsu_validate.exe --only cars --filter RX7
.local/bin/nfsu_validate.exe --scenario validate/scenarios/rennstart_1001.txt
.local/bin/nfsu_validate.exe --list --shard 2/8 # zeigt, was Scheibe 2 von 8 tun würde
.local/bin/nfsu_validate.exe --merge --out .local/validate
```

Optionen: `-data <spiel>` (Standard: Exe-Ordner, sonst `D:/development/projects/re/re-nfsu/.local/game`), `--out <ordner>` (Standard `.local/validate` neben `.local/bin`), `--shard i/n`, `--only files,cars,tracks,scenarios`, `--filter <text>` (Teilstring der Schritt-Id, etwa `track:11`), `--size 640x480`, `--views 4` (Autoansichten rundum, dazu eine von oben), `--points 4` (Kamerapunkte entlang der Route, dazu eine Gesamtansicht), `--scenarios <ordner>`, `--scenario <datei>`, `--list`, `--help`.

Arbeitsschritte: `file:<pfad>` je Chunk-Datei, `car:<ordner>` je `Cars/*/GEOMETRY.BIN`, `track:<id>` je `Tracks/TRACKB<id>.lzc`, `scenario:<name>` je `*.txt` im Szenario-Ordner. Schritt k gehört Scheibe k mod n; gefiltert wird vorher, damit jede Scheibe dieselbe Liste sieht.

Fehler in Modulen dürfen den Lauf nicht anhalten: `SetErrorMode` ohne Fehlerdialoge, jeder Schritt in `try`, jeder Leser in der Dateiprüfung für sich. Stürzt eine Instanz trotzdem ab, steht in ihrer Ergebnisdatei ein `begin` ohne `end`; der Bericht macht daraus einen Fehler, `validate.ps1` ergänzt Exitcode und erste Zeile von stderr.

## Szenario-Format

Ein Schritt je Zeile, `#` bis Zeilenende ist Kommentar, Wörter durch Leerraum getrennt. Fehler nennen die Zeile (`Zeile 6 (foo bar): unbekannter Befehl`); Befehl und Argumentzahl werden vor dem Lauf für alle Zeilen geprüft.

| Befehl | Wirkung |
|---|---|
| `load track <ID>` | TRACKB<ID>.lzc, passende STREAM-Datei (Cache), TEX<ID>TRACK.BIN, STREAM<region>_<ID>.BUN wenn nicht leer |
| `load car <NAME>` | Cars/<NAME>: Serienteile KIT00 Stufe A, sonst alle `_A`-Solids; Teilebibliotheken im Raster; steht am ersten Routenknoten, wenn eine Strecke geladen ist |
| `unload` | alles frei, auch den Stadt-Cache |
| `camera node <I>` | 12 m hinter Routenknoten I, 4 m hoch, Blick die Route entlang (wie `app/main.cpp`) |
| `camera route <PROZENT>` | wie `node`, Knoten nach Anteil der Route |
| `camera orbit <GIER> <NICK> [FAKTOR]` | um das Auto (Abstand aus den Vertex-Grenzen), sonst um den Start |
| `camera overview` | schräg von oben über die ganze Route, ohne Sichtweitenbegrenzung |
| `camera at <X> <Y> <Z> <ZX> <ZY> <ZZ>` | freie Kamera (Welt Z oben) |
| `wait <SEKUNDEN>` | Simulationsschritte zu 1/60 s, je Schritt alle `Stage::updaters` und ein Bild |
| `shot <NAME>` | Bild zeichnen, als `img/<szenario>_<NAME>.png` speichern, Deckung messen |
| `expect <METRIK> <OP> <ZAHL>` | Fehler, wenn nicht erfüllt. Metriken: `textures car_parts city_models city_placements city_sections route_nodes coverage time`; OP: `== != < <= > >=` |

Deckung = Anteil der Pixel, die nicht exakt die Löschfarbe haben. Unter 1 % gilt ein Bild als leer und wird Fehler.

Das Massen-Rendering läuft über denselben Weg: `car_scenario()` und `track_scenario()` erzeugen Szenarien (`load car X`, `camera orbit ...`, `shot w030` usw.).

## API

```cpp
namespace nfsu::validation {
FileCheck check_chunk_file(const std::string& game_dir, const std::string& rel);  // wirft nie
TrackFiles resolve_track(const std::string& game_dir, const std::string& id);      // STREAM über 0x34108
std::vector<std::string> find_chunk_files(const std::string& game_dir);
Shard parse_shard(const std::string&);  bool in_shard(size_t, const Shard&);
Scenario parse_scenario(const std::string& text, const std::string& name);
class ScenarioRunner { void add_command(name, min, max, usage, Handler); std::vector<std::string> check(const Scenario&) const; void run(const Scenario&) const; };
std::vector<uint8_t> encode_png(uint32_t w, uint32_t h, const std::vector<uint8_t>& rgb);
struct Report { void add(const std::vector<Record>&); void finish(); std::string to_json() const; std::string to_html(double) const; };
}
namespace nfsu::validate {  // nur in validate/
class Offscreen { Offscreen(int w, int h); bool begin(uint32_t rgb); void end(); Image capture(); };
class Stage { void load_car(...); void load_track(...); void camera_*(...); void render(); bool metric(...) const;
              std::vector<std::function<void(float)>> updaters; };
}
```

Erweiterungspunkte: neue Szenario-Befehle über `ScenarioRunner::add_command` (Ein- oder Zweiwortbefehle, etwa `race start`, `menu goto`), Simulation über `Stage::updaters` (bei `wait` je Schritt), neue Zahlen über `Stage::metric`, neue Satztypen im Bericht über `Report::add`.

## Belegte Formatfakten

| Fakt | Beleg |
|---|---|
| TRACKB 0x34108 (12 Byte) enthält bei +4 die Größe der Basis-STREAM-Datei | Caliko06 `docs/re/assets.md` Tabelle "Chunk ids", Zeile 0x00034108; Test `validation_inventory`: TRACKB1001 liefert 0x581d4c0 = 92.394.688 = Größe von `STREAML1RA.BUN` |
| Zuordnung Strecke zu Region über diese Größe: 1001..1008, 1102..1109 zu L1RA; 1201, 1206, 1210, 1214, 1301..1304 zu L1RB; 1202, 1305..1308 zu L1RC; 1207 zu L1RE; 1099 zu L1RX | Lauf vom 30.11.2026 (`stat stream` je Strecke), deckt sich mit den Dateinamen `STREAML1R?_<id>.BUN` in `filelist.txt` |
| `STREAML1R?_<id>.BUN` (soweit nicht leer) enthalten nur ein Texturpaket und eine Texturanimation (0xb0300100, 0x30300101..3), keine Sektionen | Chunk-Ids aus dem Lauf, z. B. `STREAML1RB_1210.BUN` 16 Chunks, 402 Texturen; Bedeutung 0x303001xx: Caliko06 `assets.md` (TexAnim) |
| Leer auch im Original: `FRONTA.BUN`, `INGAMEA.BUN`, `CHARACTERSA.BIN`, `STREAML1RA_1001..1109.BUN` | Caliko06 `census/game_files.json`, Feld `size` = 0 |
| `Support/EReg.bin` ist kein Chunk-Format (beginnt mit "CWS", gepacktes Flash der EA-Registrierung) | Dateikopf `43 57 53 06` |
| Routenknoten 0x34149: 10..100 je Strecke | Caliko06 `assets.md` Zeile 0x00034149; Lauf: 10 (1201, 1210) bis 100 (1001) |
| `GLOBAL_SKIN1` = 0xdda11455 (von BRAKES und EXHAUST benutzt, in keinem Paket) | `string_hash("GLOBAL_SKIN1")`, Name aus der Wortliste der Caliko06-Docs |
| Chunk-Zahlen je Id stimmen für 99 von 116 Ids genau mit Caliko06 überein; die übrigen 17 (Solid-Familie, Füllung) unterscheiden sich genau um eine Datei: `NFSU20MEG.bin` (21.192.256 Byte, gleiche Größe wie `Cars/WHEELS/GEOMETRY.BIN`, 1.476 Solids) fehlt in der lokalen Kopie | Vergleich `report.json` gegen Caliko06 `census/chunks.json` und `census/game_files.json`; außerdem fehlen lokal `Global/Street.bin` und `Tracks/Racer.bin` (je 128 Byte) |

## Lauf über alle Daten (30.11.2026, beast)

`pwsh -File tools/validate.ps1 -Jobs 8`: 10 bis 11 s; eine Instanz allein: 55 s, gleiche Zahlen.

| Zahl | Wert |
|---|---|
| Chunk-Dateien | 254, davon 253 fehlerfrei |
| Chunks | 215.451 |
| Texturen | 27.458 |
| Solids | 18.148 |
| Sektionen / Platzierungen | 593 / 29.715 (593 Sektionen = Caliko06 `assets.md` 0x80034100) |
| Autos / Strecken / Szenarien | 39 / 31 / 3 |
| Bilder | 360 (640x480 PNG, zusammen 51 MB) |
| Fehler / Warnungen | 2 / 49 |

Bericht: `.local/validate/report.html`. Belegbilder: `~/.claude/screenshots/re-nfsu/3253/validate-*.png`.

## Befunde in anderen Modulen (nicht hier behoben)

1. **assets/solid**: `Tracks/STREAML1RX.BUN` wirft `TRN_GUARDRAIL_01: Vertexdaten passen nicht zur Vertexzahl` (solid.cpp `read_mesh`). Weil `load_solids` dann für die ganze Datei abbricht, lässt sich Strecke 1099 gar nicht laden, und 166 Platzierungen dieser Datei finden kein Solid. Vorschlag: Vertexzahl oder Ausrichtung dieses Meshes prüfen, ein kaputtes Solid überspringen statt die Datei zu verwerfen.
2. **gfx/model, scene/city**: Je STREAM-Datei (L1RA, L1RB, L1RC, L1RE) 146 Solids mit 60-Byte-Vertex; `Model::supports` kennt nur 24 und 36, City überspringt sie (Log: "203 Formate offen" = 146 + 57 Platzhalter).
3. **Autotexturen (app, künftiges Automodul)**: Nur `Cars/<AUTO>/TEXTURES.BIN` reicht nicht. `Cars/TEXTURES.BIN` trägt die Lacke der Verkehrsautos (car_assets.md Zeile 13), und mehrere fehlende Hashes liegen in `Global/GLOBALB.BUN` (und `GlobalB.lzc`): 0xbd1f0e0a (CARBOTTOM laut car_assets.md, bei 37 Schritten), 0x5799e60b, 0xc8c5a8a4, 0x008a6835, 0xbdd2bc4e, 0xecbb8329, 0xecbb832a, 0xd195be56.
4. **Texturen in keiner Datei**: `<AUTO>_SKIN1` (Laufzeit, car_assets.md Abschnitt 5), `GLOBAL_SKIN1`, dazu unbenannte Hashes, die bei vielen Autos fehlen: 0x7b220ddf, 0xe7e4ef49 (je 20), 0x60f8b13c (18), 0x1b0763a0 (16), 0x4cdebfca, 0x0ab88f5d (je 14). Vermutlich ebenfalls zur Laufzeit erzeugt; Namen offen.
5. **assets/scenery**: Platzierungen, deren bestes Solid nicht in derselben STREAM-Datei liegt: L1RA 19, L1RB 7, L1RC 2, L1RE 1 (L1RX 166 als Folge von Befund 1). Ob sie auf Solids anderer Dateien zeigen oder Sentinel-Hashes sind (assets.md 0x34102: "skipping 0 and two sentinel hashes"), ist offen.
6. **Darstellung**: `Cars/WHEELS` erscheint fast schwarz, Bremsscheiben und Auspuff weiß (Material oder fehlende Texturen); Startbanner auf 1001 weiß (Ersatztextur).

## Offene Punkte

- Stadt-Cache: Streckeneigene Texturen (`TEX<id>TRACK.BIN`, `STREAM*_<id>.BUN`) landen im selben `TextureCache` wie die Stadt, gleiche Hashes überschreibt die zuletzt geladene Strecke. `TextureCache` kennt keine Ebenen; für exakte Bilder je Strecke bräuchte gfx eine zweite Suche oder die Stadt muss neu geladen werden.
- Die Fahrtrichtung des Autos am Start (x vorn) ist angenommen, nicht belegt.
- Fehlende Texturen der Stadt zählt der Renderer nicht (City legt die Texturhashes nicht offen); die Dateiprüfung prüft nur Slots.
- Szenarien für Rennstart und Menüs warten auf Physik, Kamera und FEng; die Befehle registrieren diese Module selbst.
- Der Vergleich der Chunk-Zahlen mit Caliko06 `census/chunks.json` lief einmalig von Hand (Python über `report.json`), nicht im Programm. Eingebaut würde er eine Kopie der Zähltabelle brauchen.

## Integrationsnotiz für app/main.cpp

`app/main.cpp` muss für dieses Paket nichts ändern; `nfsu_validate.exe` ist ein eigenes Programm. Zwei Dinge lohnen sich bei der Integration:

1. Die Ladereihenfolge der Autotexturen nach Befund 3 übernehmen:

```cpp
// Auto: eigene Texturen, Lacke der Verkehrsautos, globale Texturen (CARBOTTOM u. a., docs/module-validation.md Befund 3)
textures.add_all(load_texture_packs(ChunkFile::load(path_join(car_dir, "TEXTURES.BIN"))));
textures.add_all(load_texture_packs(ChunkFile::load(path_join(path_join(opt.data_dir, "Cars"), "TEXTURES.BIN"))));
textures.add_all(load_texture_packs(ChunkFile::load(path_join(path_join(opt.data_dir, "Global"), "GLOBALB.BUN"))));
```

2. Die STREAM-Datei einer Strecke nicht fest auf `STREAML1RA.BUN` setzen, sondern über die Validierungs-API bestimmen (sonst laufen 1201..1308 und 1099 mit der falschen Stadt):

```cpp
#include "validation/inventory.h"
// ...
const validation::TrackFiles tf = validation::resolve_track(opt.data_dir, opt.track);
if (tf.stream.empty()) throw std::runtime_error("keine STREAM-Datei für Strecke " + opt.track);
city = std::make_unique<City>(d3d, textures, tf.stream);
if (!tf.textures.empty()) textures.add_all(load_texture_packs(ChunkFile::load(tf.textures)));
const std::vector<Vec3> route = load_track_path(ChunkFile::load(tf.trackb));
```

Neue Module (Physik, Kamera, KI, Menü) hängen sich so an die Validierung: in `validate/main.cpp` (`Validator::run_scenario`) einen Befehl registrieren und für die Simulation einen Updater eintragen, etwa

```cpp
runner.add_command("race start", 0, 0, "race start", [&](const ScenarioStep&, const std::vector<std::string>&) {
    race = std::make_unique<Race>(/* ... */);
    st.updaters.push_back([&](float dt) { race->update(dt); });
});
```
