# Modul effects: Unschärfe, Partikel, Lichtschein

Karte #3253, Paket "effects", zweite Runde ("exakt wie das Original"). Code unter `engine/fx/`, Shader `shaders/filter.*` und `shaders/particle.*`, Tests in `tests/test_effects.cpp`. Quelle für jede Rechnung: Ghidra-Dekompilat von Speed.exe im Klon von Caliko06 (`census/ghidra/decomp_*.c`), nachgeprüft am Disassemblat des Speicherabbilds `dump/2/image.bin` (capstone); Konstanten aus `.data` im Abbild gelesen. Kein Code aus dem Dekompilat übernommen, nur Ablauf, Formeln und Werte.

Hinweis zu Adressen: Codeadressen stimmen zwischen Abbild und Dekompilat überein. Globale Variablen in `.bss` liegen im Abbild teils 8 oder 0x10 Byte tiefer als bei Caliko06 (z. B. Sonderkamera-Rampe `[0x736414]` im Abbild, `[0x73641c]` im Dekompilat). Hier stehen die Namen aus dem Dekompilat.

## Bausteine

| Datei | Original | Inhalt |
|---|---|---|
| `fx/speed_blur.*` | SpeedBlurPass 0x40cd40, Camera::SetCameraMatrix 0x47d070 | Rechnung der Geschwindigkeitsunschärfe ohne D3D |
| `fx/filter_quad.*` | 0x40d370, 0x40d090, 0x40d6e0 | Vollbild-Vierecke der Filterdurchgänge (Ecken, uv, Versätze) |
| `fx/post_process.*` | SceneRTCreate 0x40a890, BlurCreateRTs 0x40cb80, RenderFrame 0x40a580 | Szenen-Render-Target, `begin_scene_target`, `apply_speed_blur`, `apply_post`, `release` |
| `fx/particle_defs.*` | Particle_Load 0x402820 | Partikel-Definitionen (Chunk 0x35021) aus `Global/GLOBALB.BUN` |
| `fx/particle_system.*` | 0x402d30, 0x403a60, 0x404110, Pools 0x402720 | Partikelsystem: `emit`, `update`, `build` (Ecken für das Zeichnen) |
| `fx/car_effects.*` | Car::UpdateEffects 0x4286a0, 0x569a00, 0x465830, 0x598260 | wann Autos Qualm, Nitroflammen, Fehlzündung und Stoßfunken ausstoßen |
| `fx/lamp_flares.*` | 0x56cc40, 0x56d8d0, 0x5447c0, 0x5443f0, 0x544f30 | Lichtschein an Autolichtern und Straßenlampen |
| `fx/effects_renderer.*` | 0x404110, 0x40f3d0, 0x40c300 | D3D-Zeichnen von Partikeln und Schein, Texturen aus INGAMEB/GLOBALB |
| `fx/race_effects.*` | Reihenfolge RenderFrameMain 0x409580 | eine Schnittstelle für `app/race_mode` |
| `shaders/filter.vs/ps.hlsl` | `fx/filter.efx` (Slot 6) | vier gewichtete Abgriffe, Position unverändert |
| `shaders/particle.vs/ps.hlsl` | `fx/world.efx` (Slot 0) | Textur * Eckenfarbe * 2 |

## Was jetzt wie im Original ist

### Geschwindigkeitsunschärfe (0x40cd40)

Belegt am Disassemblat 0x40cd40..0x40d080 (Konstanten aus dem Abbild):

1. Rampe n ([0x73641c]) läuft auf die Marke "Sonderkamera aktiv" ([0x73654c]) zu: +0.2 (0x702a48) oder -0.1 (0x702a4c) je Bild, nur wenn |n - Marke| > 1/255 (0x6ccd00, double).
2. v = Geschwindigkeit des Kamera-Auges, (Position - vorige Position) / dt wie 0x47d070 (Kameraobjekt +0x1e0). Nach einem Schnitt 0 (0x47d070 kopiert dann die Matrix in die vorige, `RaceEffects::camera_cut`).
3. v mit der Blickmatrix gedreht (w = 0, 0x5ac443), normiert ab 1e-5 m/s (0x6ccb7c) zu (a, b, c).
4. Grundwert 0 bis 25 m/s (0x702a38), 1 ab 125 m/s (0x702a3c), linear dazwischen; t = Grundwert + 1.1 n (0x6cccf8, double), höchstens 0.65 (0x702a40). Unter 1/255 (0x6cc970) keine Unschärfe.
5. s = t * 0.00625 (0x702a44) * (1 + 0.5 n) (0x6cc7dc); Verschiebungen v0..v3 = (a + c, b + c, a - c, b - c) * s * 1.2 (0x6ccc64), zweiter Streifendurchgang * 4.0 (0x6cc9d8, double).
6. Durchgänge über `filter.efx`: Verkleinern auf W/2 x H/2 (0x40d370, Tabelle 0x7024b8: Gewicht 0.25 je Abgriff bei (±0.5, ±0.5) Texeln der Quelle), Streifen A -> B (0x40d090, Abgriff k verschiebt die Ecken um k * v), Streifen B -> A mit 4 v, Überblenden A über die Szene mit SRCBLEND 0xe / DESTBLEND 0xf und D3DRS_BLENDFACTOR = Byte(min(1.5 t, 1) * 255) in allen vier Kanälen (0x6ccc0c, _ftol 0x674898 schneidet ab).
7. Reihenfolge wie 0x409580: Welt, Unschärfe, dann Autos, Partikel, Schein. Deshalb bleiben die Autos scharf, eine Tiefengewichtung gibt es auf dem PC nicht.
8. Ziele: Szene in Fenstergröße A8R8G8B8 ([0x702a80] = 21), Unschärfe zweimal W/2 x H/2 A8R8G8B8 ([0x702a28] = 21, [0x702a2c] = 400, [0x702a30] = 300 im Abbild bei 800 x 600). Am Bildende kopiert 0x40a580 die Szene mit Gewicht 1 ohne Mischen in den Bildpuffer (BlurComposite(1, {Szene}, 0xffffffff, 0, 2, 2)).
9. Eingeschaltet nur auf Grafikstufe 3 (GraphicsQuality_Set 0x410ed0 setzt MOTIONBLUR [0x700e98] nur dort), hier `EffectsOptions::motion_blur`, Standard an.

### Partikel (0x402d30, 0x403a60, 0x404110)

- Definitionen: Chunk 0x35021 (Version 4, 0x220 Byte), 90 Einträge in `Global/GLOBALB.BUN`. Schlüssel +0x08 = bStringHash(Name +0x180), Textur +0x0c = bStringHash(Texturname +0x1c0), Gruppe +0x1f0 verbindet Definition und Auslöser. Die Feldbedeutungen stehen je Feld mit der lesenden Adresse in `fx/particle_defs.h`. Instanzen 0x35020 (90 Stück, ebenfalls GLOBALB) sind Weltemitter, hier noch nicht benutzt.
- Ausstoß 0x402d30 vollständig nachgebaut: Reichweite gegen drei Betrachter (+0x80), Startwert je Emitter aus dem globalen Xorshift, Menge = Zeit (Weltemitter) oder -Stärke (Autoeffekte, Restzeit danach 0), Schleife "solange Rest >= Abstand", Richtung als Kegel um die Hochachse (drei Zufallsdrehungen X, Y, Z um ±Streuung/2) oder Kurs 360° + Neigung, Ort im Quader +0x60/+0x70 durch die Emittermatrix, Startbild, Leben, Startwinkel, Tempo, Mitnahme der Emittergeschwindigkeit, Reihenfolge der Zufallszahlen wie im Disassemblat, Leben höchstens 60 s, Packen wie im Spiel (Leben * 1024, Tempo * 128, Richtung * 127), nächster Abstand 1/Rate (höchstens 240 s, bei Rate <= 0 0.1 s). Auf Grafikstufe 0/1 entsteht nur jeder zweite Partikel (0x4037c7, `low_detail`).
- Gruppen wie im Spiel: Emitter und Träger bilden eine Gruppe; wechselt der Träger, entsteht eine neue (die Emitterlisten der Oberflächen sind für alle Autos gemeinsam, 0x734460). Pools 1000 Partikel, 400 Gruppen.
- Bewegung 0x403a60: Leben in Ticks (dt * 1024, abgeschnitten), Atlasbild weiter alle 1024/Rate Ticks, je Achse quadratischer Widerstand gegen die Bewegung, Schwerkraft nur auf z, Ort mit der neuen Geschwindigkeit, Geschwindigkeit neu gepackt; Partikel mit `follow_owner` laufen mit dem Auto mit.
- Zeichnen 0x404110: Alter t = 1 - Leben / Leben der Definition, Farbe und Kantenlänge aus den fertigen Kurvenmatrizen +0x100/+0x140 mit (t³, t², t, 1), Kanäle auf 0..255, Alpha halbiert (world.efx verdoppelt), Alpha 0 wird übersprungen; Viereck aus Kamera rechts/oben mal halber Kante, uv aus dem Atlasbild; XETT_RoadSDr_SprayA wird nie gezeichnet (0x4041f0); Tiefe schreiben aus, Mischen an, Art aus dem Texturrecord (SMOKE_CS mischt mit Alpha, SFX_FIREB/XE_SPARKSA addieren).

### Autoeffekte (0x4286a0, 0x569a00, 0x465830)

- Oberflächentabelle 0x6ef2d0 (29 Oberflächen, je 7 Zeilen Gruppenname/min/max) vollständig aus dem Abbild in `kSurfaceEffects`. Effektarten-Namen 0x6f1bc8.
- Reifenqualm je Rad am Boden: Schlupf |car+0x374| über min der Oberfläche (Asphalt 5) und Kamera unter 150 m: Rutschzeit läuft, Stärke = (Schlupf - 5) / 35 * Anlauf; Anlauf 0 / 0.25 / 0.5 / 0.75 / 1 ab 0 / 0.15 / 0.7 / 2 / 4 s (0x6b7bc4..). Auf Asphalt ist das die Definition XETT_RoadSk_SmkA (SMOKE_CS, 4 s, wächst von 0.2 auf 7 m, steigt mit 0.1 m/s²).
- Spritzer (Zeile 3), Überfahren (Zeilen 0/1 nach mph, Überlappungsregel 0x428b4f), Nitro (Stärke 1, solange aktiv), Fehlzündung (nur Spieler, ab Gang 2: scharf bei Drehzahl <= 0.5 * (max - Leerlauf), zündet bei >= 0.75 * Bereich mit Stärke Gang * 2/7, Definition XES_NOS_FlameA).
- Stoß: Zeile 6 mit der Schließgeschwindigkeit (Wand: 15..50), Zeile 5 mit dem Impuls (Wand: 10..15), Emitter XECS_SolidWall_SprksA/GlowA.

### Lichtschein (0x56d8d0, 0x5447c0, 0x5443f0, 0x544f30)

- Lagen 0x6f3ef8 (9 Stück), Typen 0x6f4150 (10), Texturen 0x6f3ee8 = HEADLIGHTFLAREINNER, HEADLIGHTFLAREOUTER, HEADLIGHTGLOW (GLOBALB, alle drei additiv).
- Je Lage (am Disassemblat 0x5443f0 nachgerechnet): x = min(1, f^Exponent * Stärke), Größe a = a0 + (a1 - a0) x, halbe Kante a * clamp(z/F, kmin, kmax) * 1.5 (0x6b633c, ohne im Spiegelmodus), Mitte um den Zug zum Auge versetzt, Farbe c0 + (c1 - c0) x mit Alpha mal Ausblendung, Kanäle höchstens 255, Ecken oben links beginnend im Uhrzeigersinn mit uv (0,0) (1,0) (1,1) (0,1).
- Autolichter: Marker LEFT/RIGHT_HEADLIGHT (+0x7a5bcf69) Typ 0 (Stern + Ring), LEFT/RIGHT_BRAKELIGHT (+0xa2a2fc7c) Typ 1 (rot) wie 0x56cc40; Stärken 1.0 / 0.7, beim Bremsen 1 (0x6b5d9c..0x6b5db0).
- Straßenlampen: gefunden in `Tracks/TRACKB<id>.lzc` (JDLZ, Chunk 0x80135100 mit Kopf 0x135101 und Einträgen 0x135102 zu 0x50 Byte), Strecke 1001: 425 Laternen, alle Typ 9 (Lage 0x6f40d8, HEADLIGHTGLOW, Zug 4 m, k 0.001..0.1), Achse (0, 0, -1). Stärke 1.0 wie 0x544e90.
- Verdeckung: Tiefentest an, Tiefe schreiben aus (durchsichtige Textur, 0x40f3d0). Eine Wand vor dem Licht verdeckt den Schein, eine eigene Sichtprüfung hat das PC-Spiel nicht.

## Vermutet (nicht belegt)

- Achsen der Kameramatrix 0x78d270 (blur.md lässt Richtung und Vorzeichen offen): hier gleich den eigenen Ansichtsachsen (x rechts, y oben, z vorn), also c > 0 bei Vorwärtsfahrt; das Bild zeigt dann einen Zoom aus der Mitte heraus.
- Bedeutung und Einheit von car+0x374 (Schlupf je Rad): hier Längsschlupf `WheelState::slip_speed` und Quergeschwindigkeit des Aufstandspunkts, in m/s.
- Einheiten von Impuls und Schließgeschwindigkeit im Stoß (0x465830) und die Ausrichtung des Stoß-Emitters (Hochachse = Wandnormale).
- Positionslisten des Autos (car+0x62c + Art * 8): Räder (Listen 5..8) sind hier die Aufstandspunkte, die Listen 1 und 10 (Nitro, NOS-Abblasen) die Auspuffmarker. Spritzer nur an den Hinterrädern (das Spiel nimmt Rad 0 und 1 aus, welche das sind, ist offen).
- Ausrichtung f = dot(Lichtachse, Richtung zum Auge) und Ausblendung über den quadrierten Abstand (32000..40000, also 179..200 m); Bytefolge der Scheinfarbe als RGB (gestützt durch die rote Bremslicht-Lage 128,0,0).
- Fester Weltschritt 1/60 s für Partikel und Autoeffekte (Aufruf aus 0x420b40 mit dem Weltschritt), Startwert des globalen Zufalls (Laufzeitwert 0x54cc6b50 aus dem Abbild), bSin 0x564b10 (Polynom) als `std::sin`, `0x5ac443` als Transformation mit w = 0 für Richtungen und w = 1 für Orte.
- Indexfolge der Partikelvierecke (0,1,2), (0,2,3); 0x5447c0 geht nur die Lampen der Sektionen um die Kamera durch, hier alle der Strecke (die Abstandsgrenze blendet ohnehin aus).
- Bremswert für den Rücklicht-Schein: Spieler aus der Eingabe, KI-Autos 0 (ihre Eingabe ist nicht nach außen gegeben).

## Bewusst exakt, mit sichtbarer Folge

- Kein Halbpixel-Ausgleich in den Filterdurchgängen: Die Ecken liegen bei ±1 mit uv 0..1 wie im Spiel. Unter D3D9 tastet jedes Pixel damit zwischen vier Texeln ab, die Kopie der Szene in den Bildpuffer macht das ganze Bild (Autos eingeschlossen) leicht weicher und um einen halben Pixel versetzt. Genau so sieht Stufe 3 im Original aus. Abschalten geht über `EffectsOptions::motion_blur = false` (dann ohne Szenenziel wie Stufe 0..2).

## Nicht im PC-Spiel (gesucht, nicht gefunden)

- Farbfilter oder Bildschirmtönung: `filter.efx` hat nur die Abgriff-Summe für die Unschärfe, die anderen sechs .efx sind Welt/Auto. Die beiden einzigen weiteren Bildschirmvierecke in RenderFrameMain 0x409580 (DrawScreenQuadTextured mit [0x7364ac] und [0x7364b0], im Dekompilat gelesen) gehören zur Nebenansicht 0x740580: Texturen "RVM" und "RVM_MASK" (RVM_LookupTextures 0x408610), die zweite mit COLORWRITEENABLE 8 (nur Alpha). Das ist der Rückspiegel, kein Farbfilter. In 0x40a580 folgt nach der Szenenkopie nur noch das HUD.
- Sonnen- oder Linsenreflex: in den Namenslisten (`census/names*.tsv`) gibt es keinen Eintrag für Sonnen- oder Linsenreflex; die einzige Sonnenposition [0x735518] nutzt CarShadow_SunVector 0x56d700 für Schatten (render_pc.md). Im Code gesucht ist das nicht. Das Spiel spielt nachts.
- Nebel (FOGENABLE nur 0 in 0x408bb0) und Tiefenunschärfe (render_pc.md, blur.md).

## Offen

- Nicht auf XP-Testrechner (XP, GeForce 7800) gelaufen. D3DRS_BLENDFACTOR braucht D3DPBLENDCAPS_BLENDFACTOR; es gibt noch keine Prüfung der Fähigkeit (auf Build-Rechner vorhanden, auf der 7800 sehr wahrscheinlich, nicht geprüft).
- LIGHTSTREAKS ([0x700e9c], Stufe 3, Pfad 0x409b70, eigenes Ziel [0x71aba4]): nicht nachgebaut.
- Rückspiegel (Nebenansicht 0x740580 mit RVM/RVM_MASK) gehört nicht zu diesem Paket, fehlt ganz.
- Weltemitter (Instanzen 0x35020, Ein/Aus-Takt 0x402bd0/0x403a60, System A [0x78e980] mit 1/60 s aus 0x40a580), Smokeables und Requisiten-Emitter.
- Aufsetzen (Zeile 4, Federwege car+0x330..0x33c), Schäden (Arten 6..9, 14..28), Belagtyp je Rad (immer ROAD, die Kollision kennt keinen Belag).
- Partikel und Schein in Spiegelungs- und Würfelansichten (Modus 2), Sichtbarkeitsmaske je Ansicht (owner+0x534) und das Ausblenden der eigenen Flammen in der Innenansicht (0x404296).
- Größenprüfung des Autos vor dem Schein (FUN_00545180 < 4 Pixel), Lichtzustand bei Schäden (0x56db4c).

## Integrationsnotiz für app/race_mode

Auf diesem Zweig zeigt `nfsu.exe` noch keine Effekte: `app/` ist unverändert, die Effekte kommen erst mit diesen Zeilen ins Rennen. Getestet mit genau diesem Code als vorübergehender Änderung (danach zurückgesetzt).

Namen in Caliko06 `census/names.tsv` für einige Adressen weichen ab: 0x402d30 heißt dort Particles_UpdateEmitter, 0x4286a0 Car::UpdateTireSurfaceEffects, 0x465830 Collision::AddContactImpulse; 0x5443f0 ("Render_AdjustLighting") und 0x544e90 ("Render_QueueShadows") sind nach dem Disassemblat Lichtschein-Lage bzw. Lampen einer Sektion. Die Prüfschalter über die Umgebungsvariable `NFSU_FX` (noblur, special, front) waren nur für die Bilder und gehören nicht hinein.

`app/race_mode.h`: `#include "fx/race_effects.h"`, Mitglied `std::unique_ptr<fx::RaceEffects> fx_;`

Konstruktor (Assembly behalten, um die Solids der Teile zu kennen):

```cpp
std::vector<std::vector<uint32_t>> car_solids;
for (size_t k = 0; k < sim_->racer_count(); ++k) {
    ...
    const CarAssembly assembly = assemble(catalog, r.car, paint, human ? opt.rim : "");
    models_.push_back(std::make_unique<CarModel>(d3d, textures_, assembly));
    std::vector<uint32_t> solids;
    for (const CarPiece& piece : assembly.pieces) solids.push_back(assembly.solids[piece.solid].hash);
    car_solids.push_back(std::move(solids));
    ...
}
fx_ = std::make_unique<fx::RaceEffects>(d3d, opt.data_dir);
for (size_t k = 0; k < sim_->racer_count(); ++k) fx_->add_car(k, sim_->racer(k).car, car_solids[k]);
fx_->set_track(track_id_);
```

`log_events`, Fall Reset: neben `chase_->cut()` auch `fx_->camera_cut()` (sonst ein Bild volle Unschärfe nach dem Zurücksetzen).

`update`, nach `chase_->update(...)`:

```cpp
std::vector<fx::EffectsCar> fx_cars;
for (size_t k = 0; k < sim_->racer_count(); ++k) {
    fx::EffectsCar c;
    c.vehicle = sim_->racer(k).vehicle.get();
    c.human = k == 0;
    c.brake = k == 0 ? controls.brake : 0.0f;
    fx_cars.push_back(c);
}
fx_->update(dt, fx_cars, chase_->eye(), Mat4::look_at(chase_->eye(), chase_->look_target(), {0, 0, 1}));
```

`draw`:

```cpp
const CityView view = city_view(ctx_.device, chase_->eye(), chase_->look_target(), chase_->fov_y(), reverse_);
fx_->begin_scene(clear_color());
city_->draw(d3d, textures_, view);
fx_->after_world();
for (size_t k = 0; k < models_.size(); ++k) models_[k]->draw(d3d, textures_, sim_->racer(k).vehicle->world_matrix());
fx_->draw_overlays(view.view, view.projection, view.viewport_width);
fx_->end_scene();
if (walls_) walls_->draw(d3d, chase_->eye(), 120.0f);
```

Gerät: `RaceEffects::update` gibt die Render-Targets frei, sobald `TestCooperativeLevel` D3DERR_DEVICENOTRESET meldet; weil `update` vor `begin_frame` läuft, gelingt das Reset von `Device::try_restore` im selben Durchlauf. Ein Modus, der `RaceEffects` ohne `update` benutzt, muss vor `Device::resize` selbst `release_device_objects()` aufrufen.

Weitere Haken, die außerhalb dieses Pakets fehlen:
- Wandstöße: `RaceSimulation` gibt Kontakte nicht nach außen. Mit einem Ereignis (Auto, Ort, Normale, Eindringgeschwindigkeit) kann race_mode `fx_->contact(...)` rufen, dann sprühen Funken.
- Nitro: `physics/vehicle` hat keins; `EffectsCar::nitro` wartet darauf.
- Bremse der KI-Autos für den Rücklicht-Schein.

## Prüfung (30.11.2026, Build-Rechner)

- `pwsh -File tools/build.ps1`: gebaut unter /W4 /WX, `nfsu_test` BESTANDEN. Fälle `effects_*`: Shader-Versionen, Unschärfeformel (60 m/s: t 0.35, Verschiebung 0.002625, Blendfaktor 133; 200 m/s: 0.65 / 248; Sonderkamera nach 5 Bildern), Filtervierecke, 90 Definitionen mit Schlüsseln und Kurven, Ausstoß (Stärke 1 bei Rate 1 = zwei Partikel, Gruppenwechsel je Träger, Zeitbetrieb 10/s), Leben und Steigen des Qualms, Qualmstärke nach 1 s (0.714 * 0.5), Scheingröße (1.44 m bei 10 m, Laterne 2.93 m), 425 Laternen in TRACKB1001.
- Rennen 1001 mit `-autodrive` und vorübergehend eingebauter Integration, Bilder unter `%USERPROFILE%/.claude/screenshots/re-nfsu/3253/`:
  - `runde2-effects-reifenqualm.png`, `-reifenqualm-wand.png`: Qualm der durchdrehenden Räder (Spieler-Schlupf bis 48 m/s, Stärke bis 0.88).
  - `runde2-effects-unschaerfe-133kmh.png` (Auge rund 37 m/s, t 0.12, Blendfaktor 45: schwach, wie im Original bei diesem Tempo) und `-ohne-unschaerfe.png` (ungefähr gleiche Stelle, eigener Lauf mit MOTIONBLUR aus; die Läufe sind nicht bildgenau gleich).
  - `runde2-effects-unschaerfe-pruefschalter-t065.png`: Prüfschalter Sonderkamera (n = 1, t = 0.65), im Rennen nicht Original, zeigt die ganze Durchgangskette (strahlenförmig, Autos scharf).
  - `runde2-effects-scheinwerfer-schein.png` (Prüfkamera vor dem Startfeld), `-laternen-start.png`, `-ruecklicht-qualm.png`.
- Log je Sekunde (`Effekte: Auge ... m/s, Unschärfe t ..., Partikel ..., Schlupf ..., Lichtschein ...`). Bei vier Autos füllt sich der Gruppen-Pool (400) wie im Spiel zu erwarten, weil die Oberflächen-Emitter geteilt sind.
