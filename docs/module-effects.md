# Modul effects: Unschärfe, Partikel, Lichtschein

Paket "effects", zweite Runde ("exakt wie das Original"). Code unter `engine/fx/`, Shader `shaders/filter.*` und `shaders/particle.*`, Tests in `tests/test_effects.cpp`. Quelle für jede Rechnung: Ghidra-Dekompilat von Speed.exe im Klon von Caliko06 (`census/ghidra/decomp_*.c`), nachgeprüft am Disassemblat des Speicherabbilds der eigenen Installation (capstone); Konstanten aus `.data` im Abbild gelesen. Kein Code aus dem Dekompilat übernommen, nur Ablauf, Formeln und Werte.

Hinweis zu Adressen: Codeadressen stimmen zwischen Abbild und Dekompilat überein. Globale Variablen in `.bss` liegen im Abbild teils 8 oder 0x10 Byte tiefer als bei Caliko06 (z. B. Sonderkamera-Rampe `[0x736414]` im Abbild, `[0x73641c]` im Dekompilat). Hier stehen die Namen aus dem Dekompilat.

## Bausteine

| Datei | Original | Inhalt |
|---|---|---|
| `fx/speed_blur.*` | SpeedBlurPass 0x40cd40, Camera::SetCameraMatrix 0x47d070 | Rechnung der Geschwindigkeitsunschärfe ohne D3D |
| `fx/filter_quad.*` | 0x40d370, 0x40d090, 0x40d6e0 | Vollbild-Vierecke der Filterdurchgänge (Ecken, uv, Versätze) |
| `fx/post_process.*` | SceneRTCreate 0x40a890, BlurCreateRTs 0x40cb80, RenderFrame 0x40a580 | Szenen-Render-Target in der Größe der Ansicht (geteiltes Bild: je Spieler eins), `begin_scene_target`, `apply_speed_blur`, `apply_post`, `release` |
| `fx/particle_defs.*` | Particle_Load 0x402820 | Partikel-Definitionen (Chunk 0x35021) aus `Global/GLOBALB.BUN` |
| `fx/world_emitters.*` | 0x402820, 0x402bd0, 0x403a60 | the emitters standing in the city, with their on and off rhythm |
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

- Definitionen: Chunk 0x35021 (Version 4, 0x220 Byte), 90 Einträge in `Global/GLOBALB.BUN`. Schlüssel +0x08 = bStringHash(Name +0x180), Textur +0x0c = bStringHash(Texturname +0x1c0), Gruppe +0x1f0 verbindet Definition und Auslöser. Die Feldbedeutungen stehen je Feld mit der lesenden Adresse in `fx/particle_defs.h`. Die 90 Instanzen 0x35020 in GLOBALB stehen auf Zustand 3 und stoßen nie selbst aus, sie sind die Vorlagen der Autoemitter (siehe "Autoeffekte"); die Emitter der Stadt liegen je Strecke, siehe "City emitters".
- Ausstoß 0x402d30 vollständig nachgebaut: Reichweite gegen drei Betrachter (+0x80), Startwert je Emitter aus dem globalen Xorshift, Menge = Zeit (Weltemitter) oder -Stärke (Autoeffekte, Restzeit danach 0), Schleife "solange Rest >= Abstand", Richtung als Kegel um die Hochachse (drei Zufallsdrehungen X, Y, Z um ±Streuung/2) oder Kurs 360° + Neigung, Ort im Quader +0x60/+0x70 durch die Emittermatrix, Startbild, Leben, Startwinkel, Tempo, Mitnahme der Emittergeschwindigkeit, Reihenfolge der Zufallszahlen wie im Disassemblat, Leben höchstens 60 s, Packen wie im Spiel (Leben * 1024, Tempo * 128, Richtung * 127), nächster Abstand 1/Rate (höchstens 240 s, bei Rate <= 0 0.1 s). Auf Grafikstufe 0/1 entsteht nur jeder zweite Partikel (0x4037c7, `low_detail`).
- Gruppen wie im Spiel: Emitter und Träger bilden eine Gruppe; wechselt der Träger, entsteht eine neue (die Emitterlisten der Oberflächen sind für alle Autos gemeinsam, 0x734460). Pools 1000 Partikel, 400 Gruppen.
- Bewegung 0x403a60: Leben in Ticks (dt * 1024, abgeschnitten), Atlasbild weiter alle 1024/Rate Ticks, je Achse quadratischer Widerstand gegen die Bewegung, Schwerkraft nur auf z, Ort mit der neuen Geschwindigkeit, Geschwindigkeit neu gepackt; Partikel mit `follow_owner` laufen mit dem Auto mit.
- Exhaust flames by view (0x404286..0x4042ac, table 0x4049d4 by the position list of the definition): the car the camera is in (camera+0x280, hood and bumper view) shows none of list 10, the rear view mirror shows none of any car. The only definition with that list is XES_NOS_FlameA, for nitrous and backfire. The table has two more rules that never apply: lists 9, 11 and 26 have no definition, and lists 1, 5 and 6 need camera+0x284, which only the unused DriveCameraMover sets (0x48ac7b). `FlameView`.
- Zeichnen 0x404110: Alter t = 1 - Leben / Leben der Definition, Farbe und Kantenlänge aus den fertigen Kurvenmatrizen +0x100/+0x140 mit (t³, t², t, 1), Kanäle auf 0..255, Alpha halbiert (world.efx verdoppelt), Alpha 0 wird übersprungen; Viereck aus Kamera rechts/oben mal halber Kante, uv aus dem Atlasbild; XETT_RoadSDr_SprayA wird nie gezeichnet (0x4041f0); Tiefe schreiben aus, Mischen an, Art aus dem Texturrecord (SMOKE_CS mischt mit Alpha, SFX_FIREB/XE_SPARKSA addieren).

### Autoeffekte (0x4286a0, 0x569a00, 0x465830)

- Oberflächentabelle 0x6ef2d0 (29 Oberflächen, je 7 Zeilen Gruppenname/min/max) vollständig aus dem Abbild in `kSurfaceEffects`. Effektarten-Namen 0x6f1bc8.
- Reifenqualm je Rad am Boden: Schlupf |car+0x374| über min der Oberfläche (Asphalt 5) und Kamera unter 150 m: Rutschzeit läuft, Stärke = (Schlupf - 5) / 35 * Anlauf; Anlauf 0 / 0.25 / 0.5 / 0.75 / 1 ab 0 / 0.15 / 0.7 / 2 / 4 s (0x6b7bc4..). Auf Asphalt ist das die Definition XETT_RoadSk_SmkA (SMOKE_CS, 4 s, wächst von 0.2 auf 7 m, steigt mit 0.1 m/s²).
- Spritzer (Zeile 3), Überfahren (Zeilen 0/1 nach mph, Überlappungsregel 0x428b4f), Nitro (Stärke 1, solange aktiv), Fehlzündung (nur Spieler, ab Gang 2: scharf bei Drehzahl <= 0.5 * (max - Leerlauf), zündet bei >= 0.75 * Bereich mit Stärke Gang * 2/7, Definition XES_NOS_FlameA).
- Nitrous blow-off (kind 13, 0x428f3c..0x428faf, NFS-7665): on every world step in which the nitrous burns and the race state `*[0x736194]` is 0 to 3, so only before the start (4 is the running race). Strength 1, for every car. This is the smoke of a nitrous purge in the countdown. The definitions are XECS_NOSBlowL_SmokeA and XECS_NOSBlowR_SmokeA (group CARFX_NOS_BLOWOFF, position list 1, the front axle).
- Exhaust smoke and exhaust blow-off (kinds 11 and 12) never show in the shipped game: none of the 14 calls of 0x569a00 passes 11 or 12, and no definition in `GLOBALB.BUN` has the group CARFX_EXHAUST_SMOKE or CARFX_EXHAUST_BLOWOFF.
- Open: a race does not pass on yet that nitrous burns (`EffectsCar::nitro` is never set) or that it has not started (`CarFxInput::before_start`), so flames and blow-off do not show in the game.
- Open: the emitters of a car are copies of the 0x35020 records in GLOBALB with the same group (0x402ad0, 0x402a70), and 0x569a00 turns each one by the matrix of its record (+0x30) before the matrix of the car. Here they stand straight in car space. For the blow-off the record puts the two clouds about 0.35 m in front of the front axle and 0.7 m to the left and right, and blows them outwards.
- Contacts: see "Sparks and light streaks" below.

### Lichtschein (0x56d8d0, 0x5447c0, 0x5443f0, 0x544f30)

- Lagen 0x6f3ef8 (9 Stück), Typen 0x6f4150 (10), Texturen 0x6f3ee8 = HEADLIGHTFLAREINNER, HEADLIGHTFLAREOUTER, HEADLIGHTGLOW (GLOBALB, alle drei additiv).
- Je Lage (am Disassemblat 0x5443f0 nachgerechnet): x = min(1, f^Exponent * Stärke), Größe a = a0 + (a1 - a0) x, halbe Kante a * clamp(z/F, kmin, kmax) * 1.5 (0x6b633c, ohne im Spiegelmodus), Mitte um den Zug zum Auge versetzt, Farbe c0 + (c1 - c0) x mit Alpha mal Ausblendung, Kanäle höchstens 255, Ecken oben links beginnend im Uhrzeigersinn mit uv (0,0) (1,0) (1,1) (0,1).
- Autolichter: Marker LEFT/RIGHT_HEADLIGHT (+0x7a5bcf69) Typ 0 (Stern + Ring), LEFT/RIGHT_BRAKELIGHT (+0xa2a2fc7c) Typ 1 (rot) wie 0x56cc40; Stärken 1.0 / 0.7, beim Bremsen 1 (0x6b5d9c..0x6b5db0).
- `RaceSession::collect_fx_cars` uses each racer's last brake input for the brake light flares, including opponents.
- When a car shows no lights (0x56d8d0, 0x570d00, read in the disassembly, NFS-7660):
  - The car is too small: 0x545180 takes a ball of 3 m around it, size = 3 * F / (distance - 3 m) pixels, from 1.5 m on 2 * F, and 0 when it is more than 3 m behind the camera. In split screen the size counts 0.7 (0x6b5e00). Below 4 there are no lights. At 1024 pixels of width the lights have faded out (200 m) before that, so the rule matters in small pictures.
  - The camera is in the car (hood and bumper view, camera+0x280): its own lights are left out in every view (0x570c20).
  - The garage tries on a lamp (0x56db4c): RideInfo+0x71c is the part on trial (set by 0x504450, cleared by 0x5044c4), +0x10 of it the slot. With a head light part (13) the head lights do not glow, with a tail light part (14) the tail lights. `FrontEndFlow::tried_part`.
- **Broken lamps** glow on in the original. 0x56db4c was taken for a check of the damage, but it is the garage rule above. The list of lights of a car (+0x500) is only filled (0x56cc40), drawn (0x56dacf) and freed (0x56c20c), nothing switches a light off, and the damage state (car+0x868, +0xe0) is only read for windows, mirrors and plate (0x56ca8d, 0x56f4f3, 0x56f8b2). Own option `drag_dark_lamps`, off by default: lamps from damage stage 2 on are dark, like the mirrors that are gone then.
- In the mirrored views (`RenderFrameMain` 0x409580, read in the disassembly, NFS-7659):

| View | Street lamps | Car lights | Particles |
|---|---|---|---|
| player view, rear view mirror | mode 0 | mode 0 | yes |
| road reflection (0x4095ae..0x40966a) | mode 2 | mode 2 | no |
| cube map of the car paint (0x40967c..0x40975d) | mode 1 | no | no |

  - The particle drawing 0x404110 has only four callers, two in the rear view mirror and two in the player view. 0x4ae650, called in every view, is the road of the menu background.
  - Mode 2: the light and the z of its axis are mirrored (0x5449d0), no factor 1.5, the z of the edge vectors times 10 (0x6f3df4). This makes the long streaks on the wet road. A lamp counts as visible when a box of 10 m around it touches the view.
  - A car light is mirrored at the plane of its car when three or more wheels are on the ground (car+0x3cc), else at the ground below it (0x56dbba).
  - Mode 1: fades from 62.4 to 63.2 m, ignores the axis (x = 0), box of 2 m (0x6f41a8).
  - The focal length F goes by the width of the screen in every view (0x40dcb0 reads 0x701034). The rear view mirror here still takes the width of its own picture.
  - A car is left out when the camera sits in it, when it is hidden, or when its mask car+0x534 lacks the bit of the view (0x570c20). Here: the cars that are shown.
- Straßenlampen: gefunden in `Tracks/TRACKB<id>.lzc` (JDLZ, Chunk 0x80135100 mit Kopf 0x135101 und Einträgen 0x135102 zu 0x50 Byte), Strecke 1001: 425 Laternen, alle Typ 9 (Lage 0x6f40d8, HEADLIGHTGLOW, Zug 4 m, k 0.001..0.1), Achse (0, 0, -1). Stärke 1.0 wie 0x544e90.
- Verdeckung: Tiefentest an, Tiefe schreiben aus (durchsichtige Textur, 0x40f3d0). Eine Wand vor dem Licht verdeckt den Schein, eine eigene Sichtprüfung hat das PC-Spiel nicht.

### Sparks and light streaks (NFS-5783)

Read in the decompile and checked in the disassembly of the own memory image.

- Every body contact of `Contact::ResolveImpulse` 0x46bae0 that is closing calls 0x465830 with the contact point, the whole impulse and the speed along the surface (the relative velocity without its normal part). Within 50 m of a camera (0x4212f0, 0x6b728c) it emits row 6 of the surface table from that sliding speed (wall: 15..50 m/s) with the velocity of the faster body, and row 5 from the impulse size (10..15) with velocity 0. The emitters stand upright at the contact point (0x598260 builds an identity rotation).
- The surface of the two bodies with the higher priority (+0x30) wins (0x466350): wall 0.1 over car 0, a street prop counts with its own surface ([module-street-props.md](module-street-props.md#sound-and-splinters)). CAR has a group only in row 5 (XECI_CAR), so two cars scrape without sparks.
- Scraping emits contact particles. With damage enabled in drag, `RaceSession::update_damage` applies hits to the car model and calls `CarEffects::break_glass` for newly broken lights and windows. See [drag damage](module-drag.md) and test `car_damage_glass`.
- LIGHTSTREAKS ([0x700e9c], only graphics level 3, 0x409b70): a target of window size is faded by the blend factor 0x8296b4 (red 0.51, green 0.59, blue 0.71), every flare of the player view is drawn into it with the depth of the scene (lamp flares 0x544f30, car lights), then it is added onto the scene (ONE, ONE). A standing lamp therefore settles at about 2 times its red and 3.4 times its blue, the blue-white bloom seen in footage of the PC game. Here: `PostProcess::fade_light_streaks` / `draw_into_streaks` / `add_light_streaks`, at most 60 steps a second (the original steps once per rendered frame).
- `0x4ae650` and `0x4ae7d0` are not part of the city: they draw the road segments and flares of the menu background (object 0x746dd0, `engine/scene/fe_scene`).

### City emitters (NFS-6436)

Chimneys, smoke stacks, chemical vats, furnaces, steam, vapours, fountains, the waterfall, sparks and bird flocks.

- Data: each `Tracks/TRACKB<id>.lzc` holds its own definitions (0x35021) and placed emitters (0x35020, version 5, data aligned to 16 bytes: version at +8, count at +0xc, records of 0xc0 bytes from +0x10). Record: +0x08 own name hash, +0x0c key of the definition, +0x10 state, +0x30 world matrix, +0x70 velocity, +0x80 name. Track 1001 has 65, 1109 has 208, the drag tracks 50, several tracks none.
- Loading: `Particle_Load` 0x402820 appends the definitions to the list of GLOBALB, binds each emitter by key (0x402b40, first match) and queues it (`ParticleEmitter_Queue` 0x402bd0). States 2 and 3 never emit.
- Rhythm (0x403a60, world step 1/60 s): state 1 emits, state 0 pauses. A phase lasts `time - var * time + random(var * time)` seconds with the emitter's own generator (on: definition +0x20/+0x24, off: +0x28/+0x2c). Time 0 means the state never changes (smoke stacks). The rest of a step is carried into the next phase.
- Distance: only the range of the definition (+0x80, 200..999 m) against the camera, as for every emitter (0x402d30).
- The emitters share the pools with the cars (1000 particles, 400 groups). With the city emitters the pool is often full, mostly on tracks with many emitters (1109). The cars get the particles freed in a step first, so smoke goes on, but a burst like a hard landing gets fewer particles than it asks for. The original has the same pools and order.

### Landing and positions on the car (NFS-6436)

- Landing (0x4286a0, block 0x428bde..0x428c84, only with more than two wheels on the ground): the sum of the bump stop impulses of the four wheels since the last step (car+0x330..0x33c, written by 0x476240) against row 4 of the surface under the car. Above `min` the group of that row spawns with strength `(sum - min) / (max - min)`: `XEBO_ROAD` (flash, smoke, sparks) or `XEBO_DIRT` (dust, gravel), from 1 to 2 t*m/s on road and dirt. `SuspensionSounds::land` plays the landing sound (test `audio_landing`).
- Physics only counts the impulses (`Vehicle::bottom_out_total`), it does not change.
- Positions (car+0x62c, built by 0x56a130, chosen by definition +0x58): 0 origin, 1 front axle, 2 rear axle, 3 left side, 4 right side, 5..8 wheels (centre, CarTypeInfo phys+0x10), 10 exhaust markers. An effect spawns at every point of its list (0x569a00).
- The surface of each wheel now comes from the collision polygon (`WheelState::surface`), so tyre smoke and drive-over effects differ by surface.

## Vermutet (nicht belegt)

- Achsen der Kameramatrix 0x78d270 (blur.md lässt Richtung und Vorzeichen offen): hier gleich den eigenen Ansichtsachsen (x rechts, y oben, z vorn), also c > 0 bei Vorwärtsfahrt; das Bild zeigt dann einen Zoom aus der Mitte heraus.
- Bedeutung und Einheit von car+0x374 (Schlupf je Rad): hier Längsschlupf `WheelState::slip_speed` und Quergeschwindigkeit des Aufstandspunkts, in m/s.
- Unit of the impulse in a contact (0x465830): t*m/s, as our solver gives it.
- Spritzer nur an den Hinterrädern (das Spiel nimmt Rad 0 und 1 aus, welche das sind, ist offen). The surface under the car for drive-over and landing effects is the one of the first wheel on the ground (the original queries the ground under car+0x60).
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

Namen in Caliko06 `census/names.tsv` weichen bei einigen Adressen ab: 0x402d30 heißt dort Particles_UpdateEmitter, 0x4286a0 Car::UpdateTireSurfaceEffects, 0x465830 Collision::AddContactImpulse; 0x5443f0 ("Render_AdjustLighting") und 0x544e90 ("Render_QueueShadows") sind nach dem Disassemblat Lichtschein-Lage bzw. Lampen einer Sektion.

## Offen

- Nicht auf dem XP-Testrechner (XP, GeForce 7800) gelaufen. D3DRS_BLENDFACTOR braucht D3DPBLENDCAPS_BLENDFACTOR; es gibt noch keine Prüfung der Fähigkeit (auf dem Entwicklungsrechner vorhanden, auf der 7800 sehr wahrscheinlich, nicht geprüft).
- Damage effects 6 to 9 (radiator, engine, blown tyre and driving on a flat tyre) are never emitted. For kinds 14 to 28, the implemented glass effects cover lights and windows. The game files provide no glass emitters for mirrors or plates, and coverage of the full range is unverified.

## Prüfung (30.11.2026, Entwicklungsrechner)

- `uv run --no-project python -I tools/build.py`: gebaut unter /W4 /WX, `nfsu_test` BESTANDEN. Fälle `effects_*`: Shader-Versionen, Unschärfeformel (60 m/s: t 0.35, Verschiebung 0.002625, Blendfaktor 133; 200 m/s: 0.65 / 248; Sonderkamera nach 5 Bildern), Filtervierecke, 90 Definitionen mit Schlüsseln und Kurven, Ausstoß (Stärke 1 bei Rate 1 = zwei Partikel, Gruppenwechsel je Träger, Zeitbetrieb 10/s), Leben und Steigen des Qualms, Qualmstärke nach 1 s (0.714 * 0.5), Scheingröße (1.44 m bei 10 m, Laterne 2.93 m), 425 Laternen in TRACKB1001.
- Rennen 1001 mit `-autodrive` und vorübergehend eingebauter Integration, Bilder im Bilderordner (nicht im Repo):
  - `runde2-effects-reifenqualm.png`, `-reifenqualm-wand.png`: Qualm der durchdrehenden Räder (Spieler-Schlupf bis 48 m/s, Stärke bis 0.88).
  - `runde2-effects-unschaerfe-133kmh.png` (Auge rund 37 m/s, t 0.12, Blendfaktor 45: schwach, wie im Original bei diesem Tempo) und `-ohne-unschaerfe.png` (ungefähr gleiche Stelle, eigener Lauf mit MOTIONBLUR aus; die Läufe sind nicht bildgenau gleich).
  - `runde2-effects-unschaerfe-pruefschalter-t065.png`: Prüfschalter Sonderkamera (n = 1, t = 0.65), im Rennen nicht Original, zeigt die ganze Durchgangskette (strahlenförmig, Autos scharf).
  - `runde2-effects-scheinwerfer-schein.png` (Prüfkamera vor dem Startfeld), `-laternen-start.png`, `-ruecklicht-qualm.png`.
- Log je Sekunde (`Effekte: Auge ... m/s, Unschärfe t ..., Partikel ..., Schlupf ..., Lichtschein ...`). Bei vier Autos füllt sich der Gruppen-Pool (400) wie im Spiel zu erwarten, weil die Oberflächen-Emitter geteilt sind.
