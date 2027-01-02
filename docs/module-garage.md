# Modul garage: optisches Tuning (Karten 3519 und 3555)

CUSTOMIZE im Underground-Knotenpunkt und CUSTOMIZE RIDE im Hauptmenü führen in die Garage auf den Originalpaketen. Das Auto steht in 3D im Tunnel, die Vorschau folgt dem markierten Teil, Gekauftes steht im Spielstand, und das Auto fährt so ins Rennen.

Quellen: Caliko06-Klon (Commit `78f6fc3`), `docs/re/garage.md`, `docs/re/tuning.md`, `docs/re/car_assets.md`, Dekompilat `census/ghidra/decomp_0x4a6800_0x54c000.c` und `decomp_0x54c000_0x5f1800.c`; eigene Disassemblierung des Speicherabbilds; Daten aus `Global/GLOBALB.BUN` und `FrontEnd/FrontB.lzc`. **(V)** = im Code oder in den Daten gelesen, **(A)** = Annahme oder eigene Wahl.

## Parts

| File | Sections |
|---|---|
| [module-garage/style-and-reputation.md](module-garage/style-and-reputation.md) | Style-Punkte (Karte 3558), Rufsterne (Karte 3524) |

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/game/car_customization.h/.cpp` | `Garage`: gewählte Teile je Slot (Karriereauto, je Auto für CUSTOMIZE RIDE), Gekauftes, Zeilen im Spielstand |
| `engine/game/parts_shop.h/.cpp` | `PartsShop`: Angebot, Preis, Sperre, Vorschau, Kauf und Einbau von Teilen und Farben. Ohne Grafik |
| `engine/game/livery_shop.h/.cpp` | `LiveryShop`: Vinyls (Ebenen, Gruppen, Freischaltung) und Aufkleber (Zonen, Layouts, Marken). Ohne Grafik |
| `engine/game/decal_brands.h/.cpp` | Brand of a decal, and the way from the name of a brand to its decals |
| `engine/assets/style_rewards.h/.cpp` | Belohnungen je Style-Punktestand aus GLOBALB 0x34a08 |
| `engine/frontend/garage_screens.h/.cpp` | `GarageScreens`: die Seiten der Garage auf den Paketen, Tasten, Rückfrage |
| `engine/frontend/garage_livery_screens.cpp`, `engine/frontend/garage_paint_screens.cpp` | die Vinyl- und Aufkleberseiten; die Farbwahl |
| `engine/game/car_trade.h/.cpp`, `engine/frontend/garage_trade_screens.cpp` | Trading the career car: offer, price, parts; the three screens |
| `engine/frontend/garage_marks.cpp` | [New parts and the level icon](#new-parts-and-the-level-icon) in the bar |
| `engine/frontend/garage_presets.cpp` | [Store and Restore Custom Car](#store-and-restore-custom-car): the ten slots |
| `engine/gfx/car_skin.*` | Teilefarben in der Lackhaut, gefärbte Radtextur |
| `engine/scene/car_model.*` | Tönung (115), Neon (116) und Teilefarben (37 bis 41) am Auto |
| `tests/test_parts_shop.cpp`, `tests/test_garage_screens.cpp`, `tests/test_livery.cpp`, `tests/test_car_trade.cpp` | Regeln, Spielstand, Weg durch die Pakete, Zusammenbau |

`FrontEndFlow` kennt nur `Screen::Garage` und `Screen::RideSelect` und reicht die Tasten weiter; welches Paket läuft, sagt `GarageScreens::package()`.

## Seiten

| Seite | Paket | Einträge |
|---|---|---|
| Knoten | `MU_Garage.fng` | Visual, Performance (führt auf die Übersicht der Leistungsteile, von dort zu den [Marken](#brands-of-a-performance-part); [in CUSTOMIZE RIDE](#performance-in-customize-ride)), Trade In (nur Karriere, "Trading the career car"), außerhalb der Karriere Restore und Store Custom Car |
| Store, Restore Custom Car | `MU_GaragePresets.fng` | zehn Plätze für ein Auto aus CUSTOMIZE RIDE |
| Visual | `MU_GaragePartsChooseVisual.fng` | Body, Rims, Accessories, Paint, Decals, Vinyl |
| Karosserie | `MU_GaragePartsCategoryVisual.fng` | Frontstoßstange, Heckstoßstange, Schweller, Spoiler, Haube, Dachhutze |
| Zubehör | `MU_GarageAccessoriesCategory.fng` | Neon, Scheinwerfer, Rückleuchten, Endrohr, Scheibentönung |
| Felgenmarken | `MU_GarageRimsBrandBrowser.fng` | die sieben Marken aus Slot 118 |
| Teileliste | `MU_GaragePartsBrowser.fng` | Teile der Kategorie, Name, Preis, Schloss |
| Lackmenü | `MU_GaragePaintMod.fng` | Karosserie, Felgen, Spoiler, Motorraum, Bremssättel, Endrohr |
| Farbwahl | `PC_ColorPicker.fng` | die Farben der Gruppe, auch für Vinyls |
| Vinylebenen | `MU_GarageVinylLayerV2.fng` | vier Ebenen |
| Vinylart, -gruppe, -liste | `MU_GarageVinylType.fng`, `MU_GarageVinylGroup.fng`, `MU_GarageVinylBrowser.fng` | Art, Gruppe, Vinyls |
| Aufkleber | `MU_GarageDecals_Zone.fng`, `_Size`, `_Slot`, `_Brand` | Zone, Layout, Platz, Marke |

Symbole sind die Texturen `BROWSER_*`, `VISUAL_PART_*` und `VISUAL_RIMS_BRAND_*` aus FrontB.lzc, die Beschriftungen Sprachtexte der Konstruktoren (0x504be0, 0x505780, 0x506210, 0x512d10) **(V)**. Unter jeder Seite außer Farbwahl und Vinylebenen liegen `GarageMain.fng` und `MU_HorizontalBrowserBack.fng`.

Tasten: Pfeile wählen, Enter öffnet oder kauft, Rücktaste zurück (verwirft die Vorschau, 0x504890). C wechselt in der Farbwahl die Lackart (im Spiel zwei eigene Controllertasten), öffnet bei den Vinylebenen die Farben, wechselt bei den Aufklebermarken zwischen Schwarz und Weiß und stellt am Knoten von CUSTOMIZE RIDE das Auto auf Serie ("Change to stock"). Bei den Vinylebenen wählen Links und Rechts die Ebene, Auf und Ab tauschen sie mit der Nachbarebene (eigene Belegung, **A**).

## Regeln

- **Angebot (V, 0x507540):** Teile des Autos aus der Teile-Datenbank, bei Endrohren dazu die aus `EXHAUST`, bei Tönung und Neon die geteilten Teile. Spoiler mit der Marke `NOHATCHBACK` fehlen bei den CarTypeInfo-Indizes 0, 1 und 5.
- **Felgen (V, 0x50e7c0 und Daten):** nur die Ausführung, deren `OUTER_RADIUS` dem Reifenmaß des Autos entspricht (CarTypeInfo +0xdc, 23 bis 26 Zoll). Damit ist auch der offene Punkt "Felgenradius" aus `module-car_visual.md` erledigt: die Felgen werden nicht skaliert, sondern passend gewählt. Das Serienrad steht in jeder Markenliste vorn **(A)**.
- **Preis (V, 0x5a03d0, 0x5a08f0):** Preisliste FrontB 0x34a01, Zeile je Slot, Stufe 1 bis 3. Serienteile kosten nichts. Gekauftes wird nur einmal bezahlt.
- **Sperre (V, 0x5a1550):** Eine Stufe ist frei, wenn kein Event sie als Belohnung nennt oder das nennende Event gewonnen ist; nach dem Finale ist alles frei. Der Browser kennt Sonderfälle für einzelne Stufen (0x507831), die mit den Daten nichts ändern, weil kein Event diese Stufen als Belohnung führt.
- **Kauf (V, 0x508620, 0x5089b0):** Reicht das Geld nicht, erscheint "Your bankroll is too low to buy this part"; sonst die Rückfrage "Install this part now?" (Rücktaste = nein).
- **CUSTOMIZE RIDE (V, `[0x745e40]` = 2):** kostenlos, Teile über Stufe 1 nur nach dem Finale oder wenn schon gekauft; Farben der Stufen 2 und 3 nur, wenn die Stufe in der Karriere gekauft ist (0x4d8440). Jedes Auto behält seinen eigenen Stand, das Schnellrennen fährt damit.

## Lack, Vinyls und Aufkleber (Karte 3555)

Gelesen im Dekompilat und nachgeprüft per Disassembly des Speicherabbilds. Im Abbild liegen die .bss-Adressen 0x10 unter denen von Ghidra (`module-car_render.md`).

### Visual-Seite

Sechs Einträge: BODY, RIMS, ACCESSORIES, PAINT, DECALS, VINYL (0x505780, **V**). In CUSTOMIZE RIDE fehlt VINYL, solange kein Vinyl frei ist.

### Lack

| Regel | Quelle |
|---|---|
| Lackwahl-Menü `MU_GaragePaintMod.fng`: Karosserie, Felgen, Spoiler, Motorraum (nur wenn Motor-Tuning frei), Bremssättel (nur wenn Bremsen-Tuning frei), Endrohr (nur wenn Preiszeile 2 ab Stufe 2 frei, 0x50c309) | 0x50c0f0 **(V)** |
| Slots: 30 Karosserie, 37 Motor, 38 Spoiler, 39 Bremse, 40 Endrohr, 41 Felgen | 0x4da1a0, Slotnamen 0x6f0970 **(V)** |
| Farbgruppen (Marke der Lackteile in Slot 30): GLOSS, METAL, PEARL für Karosserie und Spoiler; sonst je eine: RIM, HOSE (Motor, Teile HOSES_*), CALIPER, MUFFLER, VINYL | 0x4d7b70 **(V)** |
| Serienteile lassen sich nicht färben ("You cannot paint stock parts.") | 0x50c5f0 **(V)** |
| Raster 6 Reihen zu 10: Reihe 1 Stufe 1, Reihen 2 und 3 Stufe 2, Reihen 4 bis 6 Stufe 3; Felder nicht freier Stufen bleiben leer | 0x4dbc70, 0x4dc280 **(V)** |
| Frei: Stufe 1 immer, Stufe 2 nach Belohnung {0, 0, 2} oder {0, 0, 3}, Stufe 3 nach {0, 0, 3}; METALLIC erscheint erst mit Stufe 2, PEARL mit Stufe 3 | 0x4d7eb0, 0x4d7b70 **(V)** |
| Stufe 2 und 3 werden einmal als Ganzes "gekauft" ("Buy Level 2 Paints ?"). Die Frage setzt nur zwei Merker (Karriere +0x1370, +0x1371) und **zieht kein Geld ab**: keine der drei Zahlfunktionen wird dort gerufen. Der Preis steht trotzdem da | 0x4dafa0, 0x4d8420, Aufrufer von 0x5a2620 **(V)** |
| Eine Farbe einer nicht gekauften Stufe wird nicht in der Vorschau gezeigt | 0x4daf10 **(V)** |
| Danach "Apply this Paint?" und Einbau | 0x4dafa0 **(V)** |

Darstellung (0x56a130, 0x56dc30, CompositeSkin 0x5a9ce0, **V**):

- Die Lackhaut hat unten rechts vier Blöcke zu 4x4 Pixeln in den Zauberfarben 0xbfff0000, 0xbf00ff00, 0xbf0000ff, 0xbfff00ff (gelesen aus `DUMMY_SKIN1`). Dort stehen die Farben der Slots 37 bis 40, ohne Wahl die Grundfarbe.
- Spoiler (nicht Serie): CARSKIN bekommt das Material aus Slot 38. Endrohr: EXHAUST_TIP aus Slot 40. Bremse: CALLIPER aus Slot 39. Felge: MAGSILVER, MAGCHROME, MAGGUNMETAL aus Slot 41.
- Felgenfarbe: die Radtextur wird mit `<TEXTURE_NAME>_WHEEL_INNER_MASK` neu gemischt, je Pixel Grundfarbe bis Grundfarbe mal Lack, Anteil = oberes Halbbyte der Maske / 15 (0x5aa800, 0x5aa510).

### Vinyls

Die Paletten in `Cars/<AUTO>/VINYLS.BIN` (alle 17522 Texturen der 39 Autos sind P8) sind als B G R A gespeichert, nicht als R G B A wie in den übrigen Paketen. Das ist gefolgert: der Mischer 0x5a8a50 gewichtet die erste Farbe mit Byte 2 des Pixels, und in den Daten (MIATA) sind damit einfarbige Vinyls rein rot, zweifarbige rot und grün, und das AutoZone-Logo ist rot. Vor dieser Karte war Rot mit Blau vertauscht, auch an den Gegnern.

| Regel | Quelle |
|---|---|
| Vier Ebenen. Menüebene 1 ist Slot 34 (Farben 54 bis 57), Ebene 4 Slot 31 (42 bis 45) | 0x4e3320 **(V)** |
| Belegte Ebene: "Replace This Vinyl or Remove Completely ?"; Taste für die Farben, zwei Tasten zum Tauschen der Ebenen | 0x4e3320 **(V)** |
| Arten: SIDE und HOOD (mit Gruppen), MANUFACTURER, BODY, UNIQUE. Gruppe = Unterindex des Teils (0 bis 14), 15 Einzelstücke, 16 Marken, 17 Karosserie | 0x4e40d0, 0x4e4c40, Daten **(V)** |
| Ein Vinyl steht nur in einer Ebene; der Einbau räumt die anderen | 0x4e56b0 **(V)** |
| Einbau setzt die Farben auf VINYL_L1_COLOR02, 01, 03, 04 | 0x4d9fa0, 0x4e6390 **(V)** |
| Farben: so viele wie `NUMREMAPCOLOURS`, aus der Gruppe VINYL; Stufen wie beim Lack, mit denselben zwei Merkern | 0x4da1a0, 0x4dafa0 **(V)** |
| Freischaltung über **Style-Punkte**: Tabelle GLOBALB 0x34a08 (114 Zeilen: Schwelle, Art, Wert). Art 0 = Gruppe und Stufe (Hash von z. B. "TEAR1"), Art 2 = Teilhash (Marken, Einzelstücke) oder "ALLCARS_BODY_n" | 0x4aa970, 0x4aa9d0, 0x4e3d80, 0x4e62b0 **(V)** |
| Ein Vinyl kostet **kein Geld**: die Rückfrage schickt 0x5eb8a6c7, bezahlt wird nur bei 0xc2ecdaeb, das weder Code noch Paket senden. Der Preis steht trotzdem da | 0x4e61f0, 0x4e6390 **(V)** |
| Liste: Gruppen zeigen in der Karriere alles mit Schloss; Marken und Einzelstücke nur Freies; CUSTOMIZE RIDE nur Freies | 0x4e5700 **(V)** |

**Versteckte Einzelstücke (V, Karte 3524).** 17 Einzelstücke bietet die Vinylliste nie an, auch nicht freigeschaltet oder im Besitz: IsHiddenUnique 0x4e2680 vergleicht den Teilhash mit 17 Namen, und der Listenfilter 0x4e28d0 wirft sie vor jeder anderen Prüfung hinaus (`vinyl_hidden`). Die Namen sind Schlüssel, nicht Anzeigenamen: SAMANTHA, EDDIE, JUNKMAN, MELISSA, DDAY, CUSTOM11 (NISMO), CUSTOM24 (LOSTPROPHETS), CUSTOM27 (ROB ZOMBIE), CUSTOM28 (PETEY PABLO), CUSTOM29 (MYSTIKAL), CUSTOM30 bis 32 (EASTSIDERZ), CUSTOM33 bis 35 (SPONSOR 1 bis 3), CUSTOM37 (FUEL). Keines hat eine Style-Belohnung; eine Freischaltung für den Spieler gibt es also nicht, nur Preset-Autos tragen sie. Die zehn Samantha-Vinyls zeigt das Spiel erst nach dem Preis (zweite Liste 0x4e27e0, nicht übernommen); ohne Zeile in 0x34a08 erscheinen sie in der Engine ohnehin nicht **(A)**.

### Aufkleber

| Regel | Quelle |
|---|---|
| Zonen: Frontscheibe, Heckscheibe, Türen, Seitenteile, Haube (Slots 20, 21, 22, 23, 24, 25, 19); Texturslot = 59 + (Zonenslot - 19) * 8 + Platz | 0x50fb00, 0x7066a0 **(V)** |
| Scheiben immer; Türen und Seitenteile nach Belohnung {0, 1, 2}, Haube nach {0, 1, 3} | 0x5101f0 **(V)** |
| Seitenteile und Haube haben zwei Layouts: Seitenteil 1 oder 2 Plätze, Haube 4 oder 8; Türen 6 Plätze, Scheiben 1 | 0x510980, 0x510f50 **(V)** |
| Anderes Layout als eingebaut: Rückfrage, dann Zone leeren | 0x510980 **(V)** |
| Haubenaufkleber nur auf der Serienhaube, sonst "Remove Custom Hood Now ?" | 0x5101f0 **(V)** |
| Marken: je Marke ein schwarzes und ein weißes Teil (Slot 58), Taste wechselt die Farbe; erster Eintrag "Remove Decal" | 0x511bf0, 0x512900 **(V)** |
| The bar names the colour the key changes to, so "Black Decal" while the white one is on the car. It stands only in the bar at the bottom left (`DecalColor_text_01` white, `_02` black), the page hides its own `DecalColorText`. On "Remove Decal" the entry is gone and the key does nothing | 0x512690, 0x511b70 (white part), 0x4e68b5, 0x4e6913, 0x4e6950, 0x512900 **(V)** |
| Every brand keeps its own colour while the page is open. The page opens on the brand last chosen with Accept, on any place, and every brand starts with white, also when its black decal is on the car | flag at +0xc of the entry: 0x511bf0, 0x512900; brand: 0x73574c, 0x5122f1, 0x5129f8 **(V)** |
| Angeboten: elf feste Marken, die Marke des Autoherstellers, gekaufte Marken ([Decals of the bought brands](#decals-of-the-bought-brands)), nach dem Finale alle | 0x511ff0, 0x51beb0 **(V)** |
| Kostenlos | kein Aufruf einer Zahlfunktion **(V)** |

## Spielstand

Neue, wahlfreie Zeilen in `nfsu-career.txt`: `parts` (Karriereauto), `owned` (Gekauftes), `ride <Auto>` (CUSTOMIZE RIDE), Werte als `slot:hash,...`; `ridelevels <Auto> <11 Zahlen>`, `preset <Platz> <Auto> <Marke> <Teile> <11 Stufen>`. Ohne begonnene Karriere wird mit `active 0` gespeichert, damit die Autos aus CUSTOMIZE RIDE erhalten bleiben. Farben, Vinyls und Aufkleber sind Slots in denselben Zeilen (31 bis 34, 37 bis 57, 19 bis 25, 59 bis 114). Dazu kommen `paintlevels <Bits>` (gekaufte Farbstufen, Bit 0 = Stufe 2), `brands <Hash>,...` (gekaufte Marken) und `style <Punkte>`. Alte Stände ohne diese Zeilen laden unverändert. Eine neue Karriere leert Karriereauto, Gekauftes und Farbstufen; die Style-Punkte bleiben.

## Darstellung

- **Tönung (V, Render 0x56dc30):** Das Material `WINDSHIELD` wird durch das Material des Teils ersetzt. Das gilt auch für Presets, die Slot 115 belegen.
- **Neon (V, 0x56a130 und 0x56f061..0x56f4xx):** Textur `<AUTO>_NEON` in einem zweiten Durchgang über das Schattengitter. Farbe aus `RED`, `GREEN`, `BLUE`, `ALPHA` des Teils, Puls zu `RED2` usw. mit |sin 4,7 t|, dazu ein Flackern der Deckkraft um eine Stufe. Mischart nach dem TPK-Record der Textur **(A)**.
- **Gegner:** Die Presets belegen Slot 115 (102 mit Tönung) und 116 (61 mit Neon), und `ApplyToRide` schreibt die Slots 0 bis 0x78 außer 19 (0x4b2a4b..0x4b2a57, **V**). Die Gegner haben beides also auch im Original; die Engine zeigt es seit dieser Karte.
- **Vorgabelack (A):** Ohne Wahl trägt ein Auto `GLOSS_L1_COLOR05`; in der Farbwahl gilt diese Farbe als eingebaut.
- **Lackwahl (A):** Die Farbfelder zeigen die doppelte Teilfarbe, weil die Pakettextur halbgrau ist.
- **Camera (A)** `MenuMode` uses orbit, front, rear and side views, plus close-ups for the hood, roof, spoiler, wheels, exhaust and headlights. The angles for each part are assumptions.

## Tempo der Vorschau

Jedes markierte Teil baut das Auto neu auf (Geometrie lesen, Lackhaut mischen, neuer Texturspeicher). Gemessen auf dem Entwicklungsrechner mit der MIATA: rund 43 ms je Wechsel, beim ersten Mal 63 ms. Auf dem XP-Testrechner nicht gemessen; ruckelt das Blättern dort, hilft ein Zwischenspeicher für die Geometrie.

## Trading the career car

Read in the disassembly of an own copy of Speed.exe 1.4 (card NFS-6418). The third entry of the career garage, "Trade In" (0x504e84), leads through three screens:

| Screen | Package | What it does |
|---|---|---|
| List | `MU_UG_TradeCareerCar.fng` (0x4c2ed0, keys 0x4c3480) | Left and right choose the car and stop at both ends (0x4c3390). The new car stands there with the parts of the old one, above it the maker, the price line and the logo `SECONDARY_LOGO_<CAR>` (0x4c2b00) |
| Performance | `MU_PerformanceStats.fng` in the modes 1 and 2 of `[0x745e4c]` (keys 0x509450) | First the car traded in, then the new one; Back goes the same way |
| Question | `MU_UG_TradeCarConfirm.fng` (0x4c3670, keys 0x4c3860) | OK trades and returns to the garage, Cancel returns to the list, Back to the performance of the new car |

- **Offer (V, 0x4c3240):** every tuner car with a folder that is unlocked (0x5a1630), except the career car.
- **Price (V, 0x4c2ed0, 0x4c3730):** 3500 for each point of the performance value, `(measure - 140) * 10 / 631` with the measure of the performance class (0x57f260, not clamped). Both cars count with the installed performance parts, the unique ones from TJ included. A faster car costs money ("Trade In Cost"), a slower one pays money out ("Trade In Rebate"). The purchase price of the cars plays no part. The amount goes off the cash and onto the money spent, also when it is negative. Without enough cash there is a message and no trade (0x4c34f7).
- **Performance parts (V, 0x4c2e1b):** stay installed and bought.
- **Body parts (V, 0x57fb80):** bumpers, skirts, roof, hood, spoiler, wide body and lights become the part of the new car with the same level and number. From a saloon to a hatchback (index 0, 1, 5) the spoiler is always number 1 of the level (0x57fde1). On level 1 that is GRIFTER, which the parts list hides on hatchbacks; on the GOLF of our engine no spoiler is to be seen then. Exhaust tip, rims, tint, neon, paint, colours and decals stay as they are. Decal areas keep place and layout, a body vinyl `<CAR>_BODY_n` becomes the one of the new car. Parts in other slots go back to stock.
- **Rating:** follows from the parts, so the stars stay as long as every part has its counterpart.
- **Bought parts (V, 0x5a34d0):** the original remembers most body parts by level and number, without the car. Ours holds part hashes, so a trade adds the same parts of the new car and keeps the old entries: what was bought once is free on every later car.

Assumptions **(A)**: the list follows the car table; the question starts on Cancel; the 3D car stays the new one on the performance screens. Not built: the HONDA name of the INTEGRA in other regions (0x4c3341, [Regions](frontend/autowahl.md#regions)).

## Performance bars

Acceleration, top speed and handling as in Speed.exe 1.4, each from 0.03 to 1 (`engine/physics/car_performance.*`, `engine/frontend/performance_bars.*`, `performance_flow.cpp`). Read from the disassembly **(V)**, not compared with a running original.

| Value | Rule | Source |
|---|---|---|
| Acceleration | the integral of acceleration less drag, up to 100 mph only, from 136 to 562, counts 72 %; nitrous 20 %; transmission level 8 % | 0x5802c0 |
| Top speed | speed where the drag wins, from 128 to 207 mph, counts 82.5 %; nitrous 17.5 % | 0x5801b0 |
| Handling | grip 25.5 %, brakes 22.5 %, springs and stabilisers 26.5 %, low weight 29.5 %, drive 10 % (best with 60 % on the rear wheels). The weights add up to more than 1 | 0x580400 |
| Limits | grip, brakes, springs, weight and nitrous count between the smallest and largest value of all tuner cars, without parts and with level 1 to 3 plus the unique parts. They are worked out from the car data at the start | 0x581d30 |
| Fields on `MU_PerformanceStats.fng` | twelve per bar: 12.05 times the value are bright, at least ten stand dim behind them | 0x59f030 |
| Bars on `GarageMain.fng` | the left end stays, the length follows the value. The markers show only in the performance shop | 0x4aeee0, 0x4aef50 |

The bars stand for the car on the screen: with the career's parts in the career, with those of the quick race in the car selection and CUSTOMIZE RIDE, without parts when choosing the first career car. While `MU_PerformanceStats.fng` is open the group `Stats` of the garage is hidden (0x2401cd38). Our performance shop is one page instead of several and keeps it, because the cash stands there: its garage bars show the car as it is, the markers and the fields at the top the level looked at **(A)**.

## Brands of a performance part

NFS-6962. `MU_GaragePerformanceBrand.fng` comes between the level and the purchase, for every path. `engine/assets/part_packages.*` reads the packages, `engine/frontend/brand_page.*` shows them.

| | Original | Source (Speed.exe 1.4) |
|---|---|---|
| Packages | FrontB chunk 0x34a0a, 16 bytes each: path, level, number, count of brands, brands. Order of the file, the first one is selected | 0x5a02c0, 0x5a0220 |
| Texts | "Brand Package" with the number, below it the brands, one per line | 0x50b9e0 |
| List | ends at both sides, the arrow there is missing | recording of the PC version |
| Accept | "Buy this part?" for a new part, "Install this part now?" for an owned one, the cursor is on OK | 0x50bb70, 0x50bbc0, recording |
| Owned level that is not installed | goes over the page again, costs nothing, the brand is written anew | 0x50b2d0, 0x50ab00 |
| Installed level, too expensive, level below missing | no page, only a message, see below | 0x50b2d0 |
| Stock | "Install this part now?", then installed without a brand, the brand of the last turbo stays | 0x50b2d0 |
| Outside the career | the same page, only "Install this part now?", no price. The brand counts for the sound as well, but opens no decals | 0x50bb70, 0x50be63, 0x50be93 |
| Order outside the career | before the finale only stock and the level above the fitted one go in. For every other level the message names a missing level, also on the way down from 3 to 1: that way leads over stock. After the finale every level goes in | 0x50b3dc, 0x50aac0 |
| "Change to stock" | forgets the brand | 0x57d183, 0x4ac807 |

The brand of a turbo picks its sound ([module-audio.md](module-audio.md)). There is one per car, not one per level. The save keeps the one of the career car in the optional line `turbobrand`, those of the cars in CUSTOMIZE RIDE in `rideturbobrand <car> <number>` (`Garage::turbo_brands`). A turbo that nobody chose a brand for sounds like the first one, HKS.

Outside the career (NFS-7650) `FrontEndFlow::accept_tuning` opens the page from CUSTOMIZE RIDE; key C in the car list opens the CUSTOMIZE RIDE hub first (0x4bd0c0), whose Performance entry leads to the overview and from there to the tuning page. Left and right only look at a level (`engine/frontend/tuning_page.*`), Accept leads over the brands to the question. Different from the original **(A)**: in CUSTOMIZE RIDE every level is there, in any order.

## Order of the levels

NFS-6980. A new level can be bought only if the level below it is installed. Owned is not enough: with level 1 taken off, level 2 waits until it is fitted again (0x50aac0). An owned level can always be fitted (0x50ab00). Accept on a level checks in this order (0x50b2d0), the messages open in `GenericOKDialog.fng`:

| Case | Answer |
|---|---|
| Level is locked | nothing happens |
| Installed already | "That part is already installed." |
| Bank below the price | "Your bankroll is too low to buy this part" |
| Level 2 without level 1 | "You must install level 1 upgrade before installing level 2 upgrade." |
| Level 3 without level 2 | the same with level 2 and 3 |

Our shop sold levels in any order before. A save from that time keeps its parts, and a level missing below the installed one can be bought at once. The original never gets into that state. The words LOCKED and OWNED in the header are our own.

## Decals of the bought brands

NFS-6981. The decal page offers a brand when one of its parts was bought in the career. Addresses are from Speed.exe 1.4.

| | Original | Source |
|---|---|---|
| Mark | one entry per brand in the career, 68 of them. Buying sets bits 1 and 2, nothing was found that tells the two apart | career + 0x1260, global 0x760148 |
| Performance part | buying marks **all** brands of the chosen package. Installing an owned level again marks nothing | 0x50bcc5 |
| Rims and other visual parts | the two part lists mark the brand of the part (CarPart + 0xc) after "Buy this part?". Only the makers of rims have decals: BBS, Enkei, Konig, MOMO, O.Z. and Racing Hart | 0x50e3c8, 0x50f808 |
| Which brand | the table of brands holds up to three spellings of the name as hashes, 0x51be80 looks for the hash in it | filled from 0x68f200 on |
| Test | **0x51beb0** answers whether a brand is open: yes for eleven fixed names, else yes when bit 1 or 2 of its entry is set, no when the table does not have it | 0x51beb0 |
| Decal page | shows a brand when 0x51beb0 says yes, when it is the maker of the car, or after the finale. The same marks count in CUSTOMIZE RIDE | 0x511ff0 |
| New career | clears all entries | 0x5a0b0c |

The engine keeps the hashes in `Garage::brands` and in the optional line `brands <hash>,<hash>` of the save. The table of the program is not copied: `engine/game/decal_brands.*` goes from the name of the brand in the language file (`BRAND_NN`) to its decals. That works in every Western language and in Korean. Kumho and Wilwood are in packages, but the game has no decals of them. Parts bought before this line existed open nothing, the save does not say which package they were.

`GENERA` (19) stands for TYC in the table of the program. No package has it and TYC is open anyway, so the engine leaves it out.

## Performance in CUSTOMIZE RIDE

NFS-7649. Read in the disassembly of Speed.exe 1.4 **(V)**, not watched in the running original.

| Rule | Source |
|---|---|
| The hub adds Visual and Performance in every mode, behind them two entries for presets outside the career, "Trade In" in the career | 0x504dc6, 0x504dfd, 0x504e02, 0x504eb6 |
| The entry is never locked. The third argument of the call that adds it is the mark for something new in the bar at the bottom, and outside the career it is always off for Performance | 0x504d84, 0x5050d0, 0x5048e0 |
| The page of a part lists stock and each level that was bought in the career. After the finale it lists all three. Other levels are missing, they do not stand there locked | 0x50a77e, 0x50ab00 |
| Nothing is paid | 0x50ab90 |
| "Change to stock" takes the performance parts off as well | 0x4acb90, 0x4ac7fa |

Key C in the car list of the quick race opens the CUSTOMIZE RIDE hub (0x4bd0c0); its Performance entry opens the overview, held to these levels as long as the garage is open. Accept leads to the [brands](#brands-of-a-performance-part). Every car of CUSTOMIZE RIDE keeps its own performance levels (0x5047db): `Garage::ride_levels`, saved in the optional line `ridelevels <car> <11 numbers>`; a car changed or restored keeps them (tests `garage_ride_levels_per_car`, `garage_presets`). The level icon and the mark of newly unlocked parts in `MU_HorizontalBrowserBack.fng` are described under [New parts and the level icon](#new-parts-and-the-level-icon).

## Store and Restore Custom Car

NFS-7651. Read in the disassembly of Speed.exe 1.4 **(V)**, not watched in the running original. The two entries `BROWSER_PRESETS` of the hub keep up to ten cars of CUSTOMIZE RIDE and bring one back later.

| Rule | Source |
|---|---|
| Outside the career (`[0x745e30]` is not 1) the hub has, after Performance, "Restore Custom Car" (index 2) and "Store Custom Car" (index 3). Both open `MU_GaragePresets.fng`; the index sets the mode of the page, 1 for Restore, 0 for Store (`[0x735dcc]`) | 0x504e02 to 0x504e76, 0x505224 |
| The page has ten slots. Each is a record of 0x338 bytes in the table of the customizable cars at 0x758c18 (+8), named `PRESET_SLOT_<n>`; a slot is used when its first word is not 0 | 0x4ac460, 0x4e7c38 |
| A slot holds the car, every part, the turbo brand (+0xc) and the performance levels (+0x2e0) | 0x4ac750 |
| The slots are part of the save game | 0x4ab120 (+0x364, 0x62d0 bytes) |
| Title: the name of the mode in `ModeTitle`. Under the row of pictures (`car_thumb`, all `GENERIC_STOCK`) the text `Presets`: the name of the car, or "Empty" | 0x4e7c80 |
| The garage shows the car of the highlighted slot; an empty slot shows none | 0x4e7cf0 |
| Store into an empty slot: at once. Into a used one: "Do you really want to replace this custom car?" first | 0x4e7e74, 0x4e7eb0 |
| Restore from a used slot: "Restoring this custom car will replace the currently tuned version of the car in the Car Select screen. Would you like to continue?". From an empty one: nothing | 0x4e7e0e, 0x4e7e1f |
| Restore writes the slot over the customization of its car and makes that car the current one, so the car selection shows it afterwards | 0x4e7f60, 0x4abe90 |

In the engine a slot is a `CustomCarPreset` in `Garage::presets`, saved as `preset <slot> <car> <brand> <parts> <11 levels>`. Both questions are `GenericDialog.fng` with Cancel chosen at first (`0xb8a7c6cd` is the hash of `button2`). After Restore the page stays open (0x4e7f60). Tests: `garage_presets`, `garage_preset_save_lines`.

## New parts and the level icon

NFS-7652. Read in the disassembly of Speed.exe 1.4 **(V)**, not watched in the running original. Both are objects of the bar `MU_HorizontalBrowserBack.fng`. `Unlocked_Icon` blinks by the script of the package.

| Rule | Source |
|---|---|
| New are the rewards of the last won career event, without unique performance parts, and the vinyls that the last booking of style points has reached. The start of the next career race and a new career forget both, looking at a part does not | 0x5a3f00, 0x49e9d0, 0x5a0ce0, 0x5a0acf |
| `Unlocked_Icon` leads from the hub over Visual and its pages to the parts whose level is new. The brands of the rims and the menu of the paint never have it | 0x504be0, 0x505780, 0x506210, 0x512d10, 0x507ec0, 0x50df60 |
| Vinyls have it in every mode, everything else only in the career | 0x504d20 |
| Decal zones: doors and quarter panels with level 2, the hood with level 3, the windows never. The pages behind a zone keep its mark | 0x50fb00 |
| A vinyl given by Samantha keeps the mark for good | 0x4e5c1b |
| `UpgradeLevelIcon` shows the level (S, 1, 2, 3, U) of a part, a rim, a vinyl and a decal zone (windows 1, doors and quarter panels 2, hood 3). All other pages hide it | 0x508188, 0x50e1aa, 0x4e60c0, 0x5100f7, 0x4f9b70 |
| Stock has a picture of its own in German, unique in Spanish | 0x6ee6f0 |

In the engine `Career::news()` holds it, saved as `news <event> <style points before> <vinyl as a reward>`; a save without the line loads, nothing is new then. The pages ask in `engine/frontend/garage_marks.cpp`. Different from the original: the level icon does not go to half its alpha for half a second while the list moves (0x4f9e60). Tests: `garage_marks_new_parts`, `garage_marks_new_vinyls`, `garage_marks_decal_zones`, `career_unlock_news`.

The first vinyls unlock at 5,000 style points (`livery_vinyl_rules`, `garage_marks_new_vinyls`). In Customize Ride, the vinyl entry appears when at least one group is available. The career garage also lists locked groups.

Samantha offers wide bodies after event 111. The [reward screens](frontend/reward-screens.md#wide-body-in-the-garage) explain where the chosen kit appears in the garage. Test `reward_wide_body`.

The engine bay (slot 12) follows the engine level: levels 2 and 3 use their own solids, level 1 keeps the stock solid (`CarOptions::engine_level`, 0x504550). Engine bay and calipers can be painted in CUSTOMIZE RIDE too once the car has the engine or brake level (`PartsShop::fitted_level`). Test `garage_engine_bay_and_paint_levels`.

## Remaining differences

- Dass die Vinylliste nach dem Einbau zu den Ebenen zurückspringt, ist eine Annahme.
- Our overview of the performance parts has no bar, so the mark of new performance parts shows on the hub and on the page of the brands only ([New parts and the level icon](#new-parts-and-the-level-icon)).

## Ends of the lists, and the way back

NFS-6997, read in the disassembly of Speed.exe 1.4, not watched in the running original.

| Rule | Source |
|---|---|
| After "yes" to fitting or removing a decal the page is left, one step back as with the Back key: to the zones for a window, to the places or the layout for the rest | 0x512900 sets +0x92 (messages 0x5583d1ce and 0x7a45b5c5), the next frame calls 0x507020 |
| The brand list stops at "Remove Decal" and at the last brand | 0x5125f0 |
| Every other list of the garage stops at both ends as well: hub, visual, body, rim brands, parts, paint menu, decal zones, layouts and places | 0x505130, 0x505cd0, 0x506e10, 0x50dc60, 0x5083c0, 0x50c430, 0x50fee0, 0x510860, 0x511810 and the copies of the other screens |
| Vinyl type, group and list stop at both ends | 0x4e2310 |
| The four vinyl layers stop at the first and the last one. Exchanging two layers goes round from one end to the other | 0x4e352f, 0x4e36a0, 0x4e3750 |
| In the colour table a step goes one field further, over one empty field at most, else the frame stays. A row does not run on into the next one | 0x4dc280 |
