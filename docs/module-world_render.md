# Modul world_render: Stadt zeichnen

Paket "world_render". Ziel: die Stadt so zeichnen, wie das Spiel es tut. Runde 1: Straße sichtbar, Texturen vollständig, Sektionen nach Kameraposition, Detailstufen, Himmel, Culling. Runde 2 (Befund: Grafik schwach, keine Effekte): die Weltdarstellung exakt nach `world.efx`, `worldreflect.efx`, `worldheadlight*.efx`, `worldbone.efx`, mit nasser Straße, Scheinwerfer, Lampen-Flares, UV-Verschiebung und Texturanimation.

Marken wie bei Caliko06: **V** = im Code, in der Disassembly des Abbilds (der eigenen Installation) oder in den Daten nachgelesen (Adresse oder Datei genannt), **I** = gefolgert/vermutet, **U** = offen.

Vorsicht beim Nachlesen: das Abbild ist ein anderer Build als Caliko06s Dekompilat. Code-Adressen stimmen, aber Teile von `.data`/`.bss` liegen im Abbild 0x8 bis 0x10 Byte tiefer (Dekompilat `0x7405e0`, Abbild `0x7405d0`; `0x73ad34` gegen `0x73ad24`; Gerät `0x73636c` gegen `0x736364`). `.rdata`-Konstanten (z. B. `0x6b7c9c`, `0x7010ac`) stimmen. Im Zweifel gilt die Disassembly des Abbilds.

## Runde 2: was jetzt wie im Original ist

Bildbelege (alle bei Nacht, Spielerauto RX7 auf dem Routenknoten, Kamera dahinter, erzeugt mit `world_night_shots`):
`runde2-world_render-1001-knoten00.png`, `-knoten40.png`, `-knoten80.png` (Strecke 1001, drei Stellen), `-1201-knoten05.png` (L1RB, Spiegelung von Auto und Hochhäusern auf der nassen Straße), `-1301-knoten30.png` (L1RC Hafen), `-1001-knoten00-spiegelziel-320x240.png` (Inhalt des Spiegelziels), `-1001-knoten80-stufe0-vergleich.png` (gleiche Stelle mit Stufe 0: ohne Spiegelung, Scheinwerfer, Flares), `-nfsu-race-1001.png` (`nfsu.exe -mode race`, App unverändert: Spiegelung und Flares, noch ohne Scheinwerfer, siehe Integrationsnotiz).

### R1. Shader statt fester Pipeline (V)

`Effects_CreateAll 0x40e180` entschlüsselt jede `.efx` (XOR 0xaa), übersetzt sie mit dem eingebauten D3DX und nimmt die erste Technik, die gültig ist; auf jeder Karte mit Shader Model 2 ist das Technik 0 (`[0x736418] = 1`). Nachgebaut ist deshalb je Datei die Technik `world` als vs_2_0/ps_2_0 (`shaders/<name>.vs.hlsl`/`.ps.hlsl`), Rechnung Zeile für Zeile wie in der `.efx`:

| Shader | Rechnung | Konstanten |
|---|---|---|
| `world` | Farbe = Textur * Vertexfarbe * 2, Alpha ebenso; UV + TextureOffset | c0..c3 WVP, c4 TextureOffset |
| `worldreflect` | Textur * Vertexfarbe * 2 + Vertexalpha * Texturalpha * Spiegeltextur, Alpha 1; Spiegeltextur an der Bildschirmposition (`y` negiert, `(xy + w) / 2`, projektiv) | c0..c3 |
| `worldheadlight` | (Kegel * Rampe * HeadlightColor + Vertexfarbe) * Textur * 2 | c4, c5..c8 HeadlightWVP, ps c0 HeadlightColor |
| `worldheadlightreflect` | wie oben plus Texturalpha * Vertexalpha * Spiegeltextur, Alpha 1 | c5..c8, ps c0 |
| `worldbone` | 3 Knochen gewichtet, Licht aus 10 Kugelflächen-Koeffizienten mal (DiffuseMin + v·n * DiffuseRange) | c4 LocalEyePos, c5..c14, c15, c16, c17.. BlendMatrices |

Unterschiede durch ps_2_0: `TextureTransformFlags = Projected` wirkt in ps_2_0 nicht, deshalb `tex2Dproj` für Spiegelung und Kegel. Zwischenwerte werden nicht auf [-1, 1] begrenzt (ps_1_1 auf GeForce 3/4 täte das; DirectX-9-Karten rechnen ps_1_x ohnehin breiter, I). Sampler wie die `sampler_state`-Blöcke: Diffus und Spiegelung WRAP, Kegel und Rampe CLAMP, alle linear mit Mip.

### R2. Welcher Effekt zeichnet was (V)

- `Mesh_FixupGroups 0x40c890` wählt einmal je Mesh über die Tabelle `0x701440` (aus dem Abbild: `{0x01, 4}`, `{0x40, 2}`, `{0x80, 5}`, sonst 0): Mesh-Flags (MeshHeader +0xc) Bit 0x01 = `worldbone`, 0x40 = `worldreflect`, 0x80 = `car`. In STREAML1RA tragen 109 Meshes 0x40, fast alle `TRS*_ROAD*` (Test `world_reflect_meshes_l1ra`).
- `Solid_QueueGroups 0x40c910` leitet beim Einreihen um (drei Tabellen mit 7 Zeigern, aus dem Abbild gelesen): mit Flag 0x200 und HEADLIGHTS `[0x700e80]` ohne Spiegelung `0x706818` (0 -> 1, 2 -> 1), mit Spiegelung `0x706798` (0 -> 1, 2 -> 3); ohne 0x200 und ohne Spiegelung `0x706898` (2 -> 0); mit Spiegelung keine Umleitung (Test `world_effect_slots`). Die Rückfallregel "Platz 1, Technik > 1, Mischtextur -> Platz 0" betrifft nur feste-Pipeline-Techniken und entfällt.
- Grafikoptionen als `WorldRenderOptions` an `CityView`, Standard Stufe 3 von `GraphicsQuality_Set 0x410ed0`: Scheinwerfer 1, Straßenspiegelung 2, Lichtschein 1, Texturanimation 1.

### R3. Nasse Straße: Spiegelung als eigene Ansicht (V, Autos in der Spiegelung I)

Das Spiel spiegelt nicht mit einer gespiegelten Kamera, sondern zeichnet vorgespiegelte Welt aus derselben Kamera:

- Ansicht 4 (`0x7405e0`, im Abbild `0x7405d0`) teilt das Kameraobjekt `0x78d270` mit der Spieleransicht (`SetBlurCameraObject 0x40a7f0`), bekommt aber das Ziel 320 x 240 (`0x408410`: +0x14 = 0x140, +0x18 = 0xf0; `SceneRTCreate 0x40a890`: A8R8G8B8 `[0x702a94] = 0x15`, Tiefe D24S8 `[0x702a98] = 0x4b`, Werte aus dem Abbild). `SceneRTSelect 0x40abd0` löscht es auf 0xff000000 und Tiefe 1.0.
- `0x408f00` meldet die Ansicht mit eax = 0x800 an (`0x40903b`), `0x53e290` macht daraus 0x10 | 0x08 | 0x40 | 0x800 = 0x858 (Test `world_reflection_view_rules`). Mit der Regel aus Runde 1 (`(Ansicht & (Platzierung ^ 0x60)) & 0xff == 0`) sind dann nur Platzierungen mit 0x40 sichtbar: 1.028 mit 0x40, 470 Spiegelkopien mit 0x42 (z. B. Ampeln unter der Straße), dazu 0x60, 0x460 usw.
- Gegenprobe Spieleransicht: `0x408f00` meldet die Ansichten 1..3 mit eax = 0x2000 an, nur Ansicht 3 (Rückspiegel) oder bei `[0x736478]` != 0 (Abbild-Adresse) mit 0x1000 (Stufe 5, Flag 0x20). Im Abbild ist `[0x736478]` 0, und keine Anweisung schreibt die Adresse direkt (Byte-Suche über .text, nur der Lesebefehl bei 0x408f80). Die Spieleransicht bleibt also bei 0x1a und Stufen 0..3 aus Runde 1 (V im Abbild, I für den ganzen Rennverlauf).
- `Section__DrawPlacement 0x445ec0`: Ansichten mit 0x800 nehmen nur Detailstufe 4 (Schwelle +0x20, Solid +0x34; 2.422 von 6.573 Slots haben eine) und negieren das Matrixelement +0x28, das Modell klappt um seinen Ursprung nach unten. Weltkoordinaten-Stücke (0x200) bleiben ungeklappt. Der Quadertest nimmt den ungeklappten Quader.
- Reihenfolge `RenderFrameMain 0x409580`: zuerst Ansicht 4; die Welt und die Autos (`RenderFrame_DrawCars`, `DrawShowcaseCarList`) nur bei `[0x700e90] > 1`, dann Emitter, dann Lampen-Flares im Modus 2. Danach die Spieleransicht. Die Straße liest das Ziel in Bildschirmposition (`worldreflect` VS); weil beide Ansichten dieselbe Kamera haben, liegt das gespiegelte Bild genau unter der Straße.
- Die Spiegelstärke malen die Künstler: Vertexalpha mal Texturalpha (Runde 1, Befund 1).
- Wie das Spiel die Autos in Ansicht 4 klappt, ist nicht nachgelesen (I). `CityView::draw_reflected_cars` ruft der Aufrufer, der Test zeichnet das Auto mit `reflected_placement_matrix` (gleiche Regel wie 0x445ec0).

### R4. Scheinwerfer des Spielerautos (V)

- Ansicht 8 (`0x740760`, Kamera `0x78ccd0`) baut `0x40a140` im Rennen aus dem Spielerauto: Auge = Position + 0.0 * vorn (`0x6b7c98`) + 0.75 * oben (`0x6b7c9c`), Richtung = normalize(vorn - (0, 0, 0.1)) (`0x6b7ca8`, 5,71 Grad nach unten), Blick über `0x40b780` (T(-Auge) * R, R-Spalten s = f x oben, u = f x s, f; Reihenfolge der Multiplikation belegt bei `0x40b8ed`). nah 1.0 (`0x6b7c94`), fern 100 (`0x702c90`), Öffnung `ftol(2.5 * 10430.378)` = 26075 Einheiten (`0x6b7cac`, `0x6cca4c`).
- `BuildProjection 0x40dd00` (aus der Disassembly): halb_h = ftol(fov * h_streckung / 2), halb_v = ftol(fov * Verhältnis / 2), m00 = cot(halb_h), m11 = -cot(halb_v), m22 = fern / (fern - nah), m32 = -m22 * nah. Typ 8 hat Verhältnis 0.6002401 (`0x6cccf0`) und h_streckung 1 (Spieleransichten 1.1, `0x6b7c70`). Ergebnis: halb_h 13037, halb_v 7825 Einheiten (Test `world_headlight_projector`).
- `Effect_SetObjectParams 0x4100a0`: HeadlightWVP = Welt * VP(Ansicht 8) * T(0.5, 0.5, 0) (Disassembly `0x4100c0..0x410138`). HeadlightColor (0.8, 0.8, 0.9, 0) aus `0x7010ac` (nur dort gelesen). Kegeltextur `HEADLIGHTS` (Hash 0x28eefa9c, GLOBALB) über `0x40e740`/`0x40e900`.
- Rampe `RampTexture_Create 0x40e560`: 64 x 1, Texel 0..32 schwarz, 33..48 weiß, 49..62 0xef.. bis 0x1f.., 63 schwarz; gelesen bei w * 0.005 + 0.5: Licht ab 3,1 m, voll bis 53 m, aus bei 100 m.
- Richtung der Kegeltextur geprüft: die Disassembly von `0x40b780` (`fsubp st(1)` = DE E9 bei `0x40b7d8`, `0x40b7e8`, `0x40b7fa`) ergibt s = f x oben (rechts) und u = f x s (unten); mit m11 < 0 liegt die obere Texturhälfte von HEADLIGHTS (128 x 64 A8R8G8B8, GLOBALB; zwei helle Lappen oben in der Mitte, Rand rundum schwarz, Bild `runde2-world_render-textur-HEADLIGHTS-4x.png`) auf der Straße unter der Achse, die schwächere breite untere Hälfte über der Achse. Weil der Rand schwarz ist, verschmiert CLAMP nichts. Der helle Keil an Bäumen und Fassaden über der Straße (`nacht_1201_30`) ist dieser obere Streulichtanteil innerhalb von 100 m, also Verhalten des Originals (V für die Rechnung, I für das Aussehen im Spiel).
- Welche Platzierungen den Scheinwerfer-Effekt bekommen: `0x409580` ruft bei HEADLIGHTS `0x4468a0` mit dem Rückruf `0x409090`, der in jeder Platzierung der Liste Flag 0x200 (+0x2e) setzt; `0x446730` setzt es nach dem Einreihen zurück. Hier: Platzierungsquader schneidet die Scheinwerferpyramide (I: die Liste von Ansicht 8 entsteht genauso über Pyramide und Stufe).

### R5. Lampen-Flares (V, Modus 2 teilweise I)

- Daten: `0x80135100` im `TRACKB<id>.lzc` (`LightPack_Load 0x540f10`): Kopf 0x135101 (Version 3 bei +8, Zahl bei +0x30), Records 0x135102 je 0x50 Byte, 16-Byte-ausgerichtet. Record: +0xc an, +0xd Typ, +0xe Flags, +0x10 Position, +0x1c gespiegelte Höhe (999.0 = noch offen), +0x20 Richtung, +0x2c Sektion. Gruppierung je Sektion `0x540d20` (Tabelle `0x740b50`, Index id % 100 + id / 100 * 10). TRACKB1001: 425 Lampen, alle Typ 9, 26 Sektionen 101..1305 (Test `world_lamp_flares_1001`).
- `LampFlares_Draw 0x544f30`: Grenzpolygon der Kamera, dessen Sichtliste, je Sektion mit id % 100 < 10 einmal (`0x544e90`), Sektionsquader gegen die Pyramide. Außerhalb aller Polygone keine Lampen.
- `LampFlare_ProjectAndFade 0x5447c0`: Modus 0 Punkt im Sichtkörper (`0x40dc60`); d² = |Auge - Lampe|², über 40000 nichts, ab 32000 ausgeblendet (`0x6b6350/54`, Modus 2 `0x6b6358/5c`); Ausrichtung a = dot(normalize(Auge - Lampe), Richtung), negativ 0 (Bit 0: Betrag); k = Tiefe / Brennweite.
- Viereck `0x5443f0` mit der Beschreibung aus `0x6f4150` (Typ 9: `0x6f40d8` = Größe 30..100, Farbe (110, 100, 75), Alpha 110..150, Exponent 1, Zug 4 m zur Kamera, k 0.001..0.1, Textur 2): x = min(1, a^exp * Stärke), halbe Kante = Größe * clamp(k) * 1.5 (`0x6b633c`; nicht im Modus 2), Farbe lerp, Alpha mal Ausblendung, Kanäle höchstens 255, Ecken c ± R ± U mit den Kameraachsen, UV (0,0) (1,0) (1,1) (0,1). `0x40c300` legt die Farbe als A, R, G, B ab und zeichnet einen Fächer mit `world.efx`, Einheitsmatrix und dem Mischzustand der Textur (HEADLIGHTGLOW: +0x56 = 2 additiv). In der Spieleransicht ohne Tiefe schreiben (`0x409580` um `LampFlares_Draw`).
- Reihenfolge (`0x409580`): Welt, Autos, Emitter, Partikel, dann Flares. `CityView::draw_cars` ruft die Autos an dieser Stelle; ohne Rückruf zeichnet der Aufrufer sie nach `draw` und sie liegen über den Flares.
- Spiegelung (Modus 2): Mitte auf der gespiegelten Höhe g - (z - g) (Boden g über `GroundQuery__FindSurfaceBelow 0x440a40`, hier `TrackCollision::surface_below`; unter 0,05 m Abstand keine), z-Anteile von R und U mal 10 (`0x6f3df4`): die langen Lichtstreifen auf der nassen Straße. Der Sichtkörpertest im Modus 2 ist im Spiel ein Quader (`0x40db20`), hier der Punkt (I).

### R6. UV-Verschiebung und Texturanimation (V)

- `RenderQueue_BindMaterial 0x40f3d0` (Disassembly `0x40f590..0x40f681`, `0x40ec20`, `0x40ec90`), nur für die Effekte 0 und 1 und bei `[0x700ea4]`: t = Zähler `[0x73ad24]` * 0.00025 (`0x6cca38`; der Zähler startet bei 4000, `0x41f7da`, also Sekunden, I). Art +0x52: 3 = fest (+0x5e, +0x60) * -1/32768 (`0x6ccba0`); sonst (Art 2 zuerst in Stufen von +0x58 / 256 s) u = frac(t * +0x5a / 32768), v = frac(t * +0x5c / 32768), frac = x - ftol(x). STREAML1RA hat 9 solche Texturen.
- `TexAnim::Update 0x545ea0`: je Satz Bild = ftol(Bilder je Sekunde * t) % Anzahl, Eintrag i zeigt die Textur von (i + Bild) % Anzahl. Daten `0xb0300100` in den STREAM-Dateien (Satz 0x34 Byte, Bilder 16 Byte). STREAML1RA: 17 Sätze, z. B. ANM_WATERA_ (14 Bilder, 10/s), SFX_TRAFFICLIGHTRED, SGN_LI_B16_NEO. Umgesetzt als Hash-Umleitung beim Zeichnen.
- Ohne `CityView::time` nimmt die Stadt ihre eigene Uhr (GetTickCount ab Laden).

### R7. Was bewusst abweicht

- Undurchsichtig vor gemischt (Runde 1): das Spiel zeichnet nach Effekt sortiert in Warteschlangenreihenfolge. Bleibt so, weil gemischte Flächen keine Tiefe schreiben.
- Flag 0x200 über die Scheinwerferpyramide statt über eine eigene Liste von Ansicht 8 (R4).
- Während das Spiegelziel gezeichnet wird, liest ein spiegelnder Effekt darin statt des Ziels eine leere Textur (schwarz, also wie `world`). Im Spiel wäre das Ziel zugleich Quelle; vorkommen kann es nur bei 0x240/0x260-Platzierungen mit Straßenmesh.
- Das Spiegelziel liegt in D3DPOOL_DEFAULT. Damit `Device::resize` (Reset) nicht scheitert, gibt `City::draw` es am Ende jedes Bilds frei, solange der Aufrufer nicht `keep_device_resources(true)` setzt (Integrationsnotiz). Gemessen mit `NFSU_SHOT_BENCH=1` (200 Bilder, Entwicklungsrechner, VSync an): 1001 Knoten 0 24,46 ms behalten gegen 24,53 ms neu, Knoten 40 19,53 gegen 20,63, Knoten 80 19,41 gegen 19,21, 1201/5 23,08 gegen 24,21, 1301/30 19,35 gegen 19,53. Der Unterschied liegt unter 1,2 ms. Stufe 0 (ohne Spiegelung, Scheinwerfer, Flares) braucht an 1001/0 und /40 20,36 und 17,66 ms: die Effekte kosten 2 bis 4 ms, der Rest ist Sektionswahl und Zeichenaufrufe wie in Runde 1.
- `worldbone`: Knochen in Ruhehaltung (Einheitsmatrizen), Licht als gleichmäßiges Grau 0.5 (Annahme, I). Wer HarmonicCoeff, DiffuseMin und DiffuseRange für die Welt setzt, ist nicht nachgelesen (U).

## Fehlende Texturen (V)

Befund (Karte 3492): auf 1301 findet die Stadt 257 Textur-Hashes in keinem geladenen Paket, auf 1001 und 1102 nur 3. Die Ersatztextur des `TextureCache` ist deckend weiß, abseits der Fahrbahn waren davon Boden, Baumkronen und Häuser weiß.

**Was das Spiel tut.** Es zeichnet solche Gruppen gar nicht:

1. `TexturePack_FixEntries 0x545900` merkt sich beim Laden den Record `DEFAULTALPHA` (Hash 0x66994f4a, GLOBALB) in `[0x735514]` (`0x545998..0x5459aa`).
2. `Solid_ResolveTextures 0x53f9b0` sucht jeden Hash der Texturtabelle mit `Texture_FindByHash 0x5461c0(h, 1, 0)`. Das liefert für Unbekanntes (und für Hash 0) eben diesen Record.
3. `Solid_QueueGroups 0x40c910` vergleicht je Gruppe den Hash des Records (+0x24) mit `[0x78a4d0]` (statisch auf string_hash("DEFAULTALPHA") gesetzt, `0x689af0`) und reiht sie bei Gleichheit nicht ein (`0x40ca03..0x40ca0c`, Sprung nach `0x40ca60`).

Namen aus Caliko06 `census/names_assets.tsv` (0x545900, 0x5461c0) und `census/names_carfx.tsv` (0x40c910). `City::draw_items` macht es genauso (`CityDrawStats::groups_without_texture`).

**Kommen sie später per Streaming?** Nein. Alle 343 Texturen von `STREAML1RB.BUN` liegen in Blöcken, die 1301 lädt, und die 257 sind nicht darunter. 256 davon stehen in Paketen anderer Strecken (`STREAML1RB_1201.BUN`, `_1206`, `STREAML1RA.BUN` und weitere), die TRACKB1301 nicht nennt, eine (0x6d37fd79, `XO_RAILWAYSTOP_1B_00`) hat keine Datei der Installation. `0x4496a0` baut nur `STREAM%s.BUN` und `STREAM%s_%d.BUN` mit der eigenen Strecken-id. Die Nachauflösung `0x53f9f0` (DEFAULTALPHA-Einträge nach dem Laden eines Pakets) findet also nichts.

**Warum fällt es im Spiel nicht auf?** Die Driftstrecken haben kleine Pakete (`STREAML1RB_1301.BUN` 200 Texturen, `_1201` 402), und darin ist alles, was von der Fahrbahn aus zu sehen ist: auf 1301 bis 1308 lässt der Test an bis zu 24 Routenknoten in vier Richtungen keine Gruppe aus, und ein Rennen auf 1301 (Spieleransicht, Spiegelung, Cubemap) fragt keine der 257 an. Die Zahl 257 stammt aus der Zählung beim Laden, die jeden Hash der Szeneriemodelle prüft.

**Die drei auf 1001** (alle L1RA-Strecken): 0x828dcf0b (`XO_POWERTOWER_1B_00`) und 0x74cfb820 (`XB_WH_CARGOSHED1_1B_00`) hat keine Datei der Installation, 0x2f93d9e1 (`OBJ_CONTAINER_TOPS`, an `XO_CONTAINERA_1B_00`) nur `STREAML1RE_1207.BUN`. Das sind Lücken der Spieldaten.

Hashes, die keine Datei der Installation enthält (alle übrigen fehlenden stehen in Paketen anderer Strecken): L1RA 0x828dcf0b, 0x74cfb820; L1RB (1201..1214 ohne 1202 und 1207, 1301..1304) 0x6d37fd79; 1202 und 1305..1308 0x1ada161e, 0xb5185fd3; 1207 0x74cfb820, 0x0a1b0c98, 0x3eae8fc3, 0x5e449534, 0x647e15ce. Bei 1202 und 1207 sind das alle fehlenden.

Fehlende Hashes je Strecke (Test `world_textures_all_tracks`, Obergrenzen):

| Strecken | fehlen | Texturen der Szenerie |
|---|---|---|
| 1001..1008, 1102..1109 | 3 | 1372 |
| 1099 | 0 | 40 |
| 1201 / 1210 | 60 | 728 / 719 |
| 1202 | 2 | 609 |
| 1206 / 1214 | 108 | 719 / 724 |
| 1207 | 5 | 300 |
| 1301..1304 | 257 | 728 / 729 |
| 1305..1308 | 231 | 621 |

Autos zeichnen über dieselbe Funktion (`0x56f549` u. a.) und folgen derselben Regel, siehe `module-car_visual.md`, "Texturen ohne Datei". Die Menüszene löst ihre Lücken selbst auf (`frontend/autowahl-hintergrund-profile.md`). `Model::draw`, das nur sie benutzt, hat deshalb keine eigene Abfrage.

## Was das Modul kann (Stand Runde 1, weiter gültig)

- Liest die Streamingtabellen einer Strecke aus `TRACKB<id>.lzc` (Blöcke, Grenzpolygone, Sichtlisten, Immer-Liste) und die Streckentabelle aus `GLOBALB.BUN` (Region, also welche STREAM-Datei).
- Lädt alle Blöcke, die die Strecke braucht, aus `STREAM<region>.BUN` und `STREAM<region>_<id>.BUN` (Texturpakete, Solids, Sektionen, Texturanimationen) sowie die Texturen aus GLOBALB, INGAMEB und `TEX<id>TRACK.BIN` (Himmel), dazu die Lampen-Flares aus TRACKB.
- Wählt je Bild die Sektionen nach dem Grenzpolygon, in dem die Kamera steht, verwirft Platzierungen nach Ansichtsflags, wählt die Detailstufe nach projizierter Größe und testet den Platzierungsquader gegen die Sichtpyramide.
- Zeichnet je Textur mit dem Zustand aus dem Texturrecord: Alphatest, Alphamischung oder additiv. Undurchsichtiges kommt zuerst, Gemischtes danach.
- Zeichnet die Himmelskuppel SKYDOME vor allem anderen.
- Liefert eine Blickmatrix für die rechtshändige Z-oben-Welt (`world_view_matrix`).

Bilder Runde 1: `world_render-vorher-1001-start.png`, `world_render-1001-knoten00-start.png`, `-knoten33.png`, `-knoten66.png`, `world_render-1201-knoten03-L1RB.png`.

## Dateien und API

| Datei | Inhalt |
|---|---|
| `engine/scene/world_effects.h/.cpp` | Regeln ohne D3D: `WorldRenderOptions`, `mesh_effect`, `remap_effect`, `reflection_view_flags`, `choose_lod_for_view`, `reflected_placement_matrix`, `game_look_at`, `game_projection`, `headlight_projector`, `headlight_texture_matrix`, `headlight_ramp_texels`, `texture_scroll`, `texture_anim_frame`, `flare_descriptor`, `lamp_flare_quads`, `lamp_mirror_height` |
| `engine/gfx/world_shaders.h/.cpp` | Shaderprogramme, Vertexdeklarationen (24, 36, 60 Byte), Rampe, Spiegelziel 320 x 240 |
| `engine/assets/scenery_flares.h/.cpp` | `load_lamp_flares(trackb)` (0x80135100) |
| `engine/assets/texture_material.h/.cpp` | Material mit UV-Verschiebung (+0x52..+0x60), `load_texture_animations` (0xb0300100) |
| `shaders/world*.hlsl` | world, worldreflect, worldheadlight, worldheadlightreflect, worldbone |
| `engine/assets/track_stream.h/.cpp` | `TrackStream load_track_stream(trackb, track_id)`: `rows` (0x34107), `boundaries` (0x34151 + 0x34152), `always` (0x34154), `find_boundary(x, y)` |
| `engine/assets/scenery_lod.h/.cpp` | `load_scenery_lods(file)`: Detailstufen-Schwellen je Slot (0x34102 +0x18) |
| `engine/scene/world_view.h/.cpp` | `player_view_flags`, `placement_visible`, `projected_size`, `choose_lod`, `select_sections`, `wanted_sections`, `Frustum`, `world_view_matrix` |
| `engine/scene/city.h/.cpp` | `City`: Laden und Zeichnen (Spiegelung, Spieleransicht, Flares), `CityView`, `CityDrawStats` |
| `engine/gfx/model.h/.cpp` | `Model`: Puffer und Gruppen (`bind_buffers`, `draw_group`), `Model::draw` (feste Pipeline, nfsu_validate), `MaterialTable` |
| `tests/test_world_effects.cpp` | 7 Fälle gegen Abbild-Konstanten und Daten, dazu `world_night_shots` (Bildbelege, mit `NFSU_SHOT_BENCH=1` auch Bildzeiten; nur mit `NFSU_SHOT_DIR`) |
| `tests/test_world_render.cpp` | Runde 1: 7 Fälle, `world_render_shots` |
| `tests/test_world_textures.cpp` | `world_textures_all_tracks`: alle 31 Strecken laden, fehlende Hashes gegen Obergrenzen, ausgelassene Gruppen entlang der Route (etwa 17 s) |

Bildbelege erzeugen:

```
set NFSU_SHOT_DIR=D:/.../.local/shots
set NFSU_SHOT_TRACKS=1001:0,40,80;1201:5;1301:30      (Routenknoten je Strecke)
set NFSU_SHOT_PLAIN=1                                  (optional: Stufe 0 zum Vergleich)
.local/bin/nfsu_test.exe <spiel> world_night_shots
```

Je Knoten `nacht_<strecke>_<knoten>.bmp` und `..._spiegel.bmp` (Inhalt des Spiegelziels).

## Befunde Runde 1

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

Fehlende Texturen: Von 1.398 Textur-Hashes der Solids in STREAML1RA fehlen 24 in der Datei. 19 davon liegen in GLOBALB, INGAMEB oder TEX1001TRACK.BIN (Himmel SKY_OVERCASTA und SKY_OVERCASTA_CAP). Die Stadt lädt diese Dateien jetzt mit. Für 1001 bleiben 3 übrig, siehe "Fehlende Texturen".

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

- **worldbone-Licht** (U): wer HarmonicCoeff[10], DiffuseMin, DiffuseRange und BlendMatrices der Zuschauer setzt (Kandidaten: Lichter `0x40f7c0`, Lichtbaum `0x80135000`, `CarRender_LitBodyPathA` aus 0x446730 für Meshes mit Byte +0xe & 0x40, das bei 0x4081 nicht gesetzt ist). Animation (EAGL, `0x5a4de0`) fehlt.
- **Lichtbaum 0x80135000** (TRACKB, `LightPack_Load 0x540f10` Zweig 0x541026): gelesen wird er nicht. Er gehört vermutlich zum Autolicht (I).
- **Autos in der Spiegelung**: wie `RenderFrame_DrawCars` die Autos für Ansicht 4 klappt, ist nicht nachgelesen; der Test nimmt die Regel von 0x445ec0 (I).
- **Gruppenquader** (`0x40c910`: Gruppenflag Bit 0 oder Ansichtsflag 0x04, sonst `0x40db20` je Gruppe) ist nicht umgesetzt; jede Gruppe einer sichtbaren Platzierung wird gezeichnet, außer denen ohne Textur (siehe "Fehlende Texturen").
- **Emitter** (`DrawEmitters 0x4ae650`, `Emitters_DrawFlares 0x4ae7d0`), Partikel, Autolicht-Flares (`0x570d00`, `0x570c70`) und Lichtstreifen (`0x409b70`) sind nicht in diesem Paket.
- **Lampen-Flares**: die neun geneigten Lampen von 1001 und andere Flare-Typen als 0, 7, 8, 9 sind nicht gegen das Spiel geprüft; der Zweig mit `[0x735550] != 0` (alle Lampenlisten ohne Grenzpolygon) ist nicht umgesetzt.
- **Zeitbasis**: `[0x73ad24]` (UV-Verschiebung) und `[0x6f08a0]`/`[0x6f0888]` (Texturanimation) laufen im Spiel als Zähler; dass beide hier als Sekunden seit dem Laden laufen dürfen, ist I.
- **Spielerkamera**: das Spiel baut die Projektion der Spieleransicht mit `0x40dd00` (horizontale Streckung 1.1, Verhältnis * 1.21); die App nimmt `Mat4::perspective` (nicht dieses Paket). Spiegelziel und Bild haben nur bei 4:3 dasselbe Verhältnis; bei anderem Fensterformat verschiebt sich die Spiegelung leicht, wie im Spiel auch (I).
- Aus Runde 1 weiter offen: Nachladen und Verdrängen, Hüllbaum 0x34104, Qualitätsmodus 1, Ansichtsflag 0x01 und Flag 0x100, `height_near` nur Schätzung, Detailstufen an der echten Bildbreite.

## Integrationsnotiz für app/

Die Stadt zeichnet ohne Änderung an app/ schon mit Spiegelung, Lampen-Flares, UV-Verschiebung und Texturanimation (Stufe 3). Für den Scheinwerfer und die Autos in der Spiegelung braucht `app/race_mode.cpp` (und für den Streckenbetrachter `app/viewer_modes.cpp`) drei Zeilen:

```cpp
// RaceSession::draw()
CityView view = city_view(ctx_.device, chase_->eye(), chase_->look_target(), chase_->fov_y(), reverse_);
const Mat4 player = sim_->racer(0).vehicle->world_matrix();     // Zeilen vorn, links, oben, Position
view.headlight_car = &player;                                    // Ansicht 8, 0x40a140
view.time = float(sim_->race().race_time());                     // optional: Spielzeit statt eigener Uhr
view.draw_reflected_cars = [&](IDirect3DDevice9* d) {            // nur bei road_reflection >= 2
    for (size_t k = 0; k < models_.size(); ++k)
        models_[k]->draw(d, textures_, reflected_placement_matrix(sim_->racer(k).vehicle->world_matrix()));
};
city_->draw(d3d, textures_, view);
```

`TrackViewer::draw()` genauso mit `view.headlight_car = &car_world_;` (das stehende Auto am Start).

Autos vor den Flares (`0x409580`: Welt, Autos, Emitter, Flares): statt die Autos nach `city_->draw` zu zeichnen, sie in `view.draw_cars` übergeben:

```cpp
view.draw_cars = [&](IDirect3DDevice9* d) {
    for (size_t k = 0; k < models_.size(); ++k) models_[k]->draw(d, textures_, sim_->racer(k).vehicle->world_matrix());
};
city_->draw(d3d, textures_, view);   // danach keine Autos mehr zeichnen
```

Reset und Fenstergröße: das Spiegelziel liegt in D3DPOOL_DEFAULT. Standardmäßig gibt `City::draw` es am Ende jedes Bilds frei und legt es im nächsten neu an, damit `Device::resize` nicht scheitert. Sauberer ist: vor `device.resize(...)` bzw. vor jedem `Reset` in `Device::try_restore` für alle lebenden Städte `city->release_device_resources()` aufrufen (z. B. über eine neue `Mode::release_device_resources()`), dann einmalig `city->keep_device_resources(true)` setzen.

Grafikstufe: `view.options` ist Stufe 3 (`GraphicsQuality_Set 0x410ed0`). Eine Menüoption oder ein Schalter in `app/options.cpp` (z. B. `-quality 0..3`) kann die vier Felder nach der Tabelle aus `render_pc.md` setzen: Stufe 0 alles 0 außer `light_glow = 1`, `texture_animation = 1`; Stufe 1 `road_reflection = 1`; Stufe 2 und 3 `headlights = 1`, `road_reflection = 2`.

`nfsu_validate` (`validate/stage.cpp`) zeichnet weiter über die alte Schnittstelle ohne Strecke; dort gibt es mangels Grenzpolygon keine Lampen und keine Spiegelung, die Straßen-Meshes zeichnen dann wie `world` (schwarze Spiegeltextur).
