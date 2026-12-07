# Modul garage: optisches Tuning (Karten 3519 und 3555)

CUSTOMIZE im Underground-Knotenpunkt und CUSTOMIZE RIDE im Hauptmenü führen in die Garage auf den Originalpaketen. Das Auto steht in 3D im Tunnel, die Vorschau folgt dem markierten Teil, Gekauftes steht im Spielstand, und das Auto fährt so ins Rennen.

Quellen: Caliko06-Klon (Commit `78f6fc3`), `docs/re/garage.md`, `docs/re/tuning.md`, `docs/re/car_assets.md`, Dekompilat `census/ghidra/decomp_0x4a6800_0x54c000.c` und `decomp_0x54c000_0x5f1800.c`; eigene Disassemblierung des Speicherabbilds; Daten aus `Global/GLOBALB.BUN` und `FrontEnd/FrontB.lzc`. **(V)** = im Code oder in den Daten gelesen, **(A)** = Annahme oder eigene Wahl.

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/game/car_customization.h/.cpp` | `Garage`: gewählte Teile je Slot (Karriereauto, je Auto für CUSTOMIZE RIDE), Gekauftes, Zeilen im Spielstand |
| `engine/game/parts_shop.h/.cpp` | `PartsShop`: Angebot, Preis, Sperre, Vorschau, Kauf und Einbau von Teilen und Farben. Ohne Grafik |
| `engine/game/livery_shop.h/.cpp` | `LiveryShop`: Vinyls (Ebenen, Gruppen, Freischaltung) und Aufkleber (Zonen, Layouts, Marken). Ohne Grafik |
| `engine/assets/style_rewards.h/.cpp` | Belohnungen je Style-Punktestand aus GLOBALB 0x34a08 |
| `engine/frontend/garage_screens.h/.cpp` | `GarageScreens`: die Seiten der Garage auf den Paketen, Tasten, Rückfrage |
| `engine/frontend/garage_livery_screens.cpp` | die Lack-, Vinyl- und Aufkleberseiten |
| `engine/gfx/car_skin.*` | Teilefarben in der Lackhaut, gefärbte Radtextur |
| `engine/scene/car_model.*` | Tönung (115), Neon (116) und Teilefarben (37 bis 41) am Auto |
| `tests/test_parts_shop.cpp`, `tests/test_garage_screens.cpp`, `tests/test_livery.cpp` | Regeln, Spielstand, Weg durch die Pakete, Zusammenbau |

`FrontEndFlow` kennt nur `Screen::Garage` und `Screen::RideSelect` und reicht die Tasten weiter; welches Paket läuft, sagt `GarageScreens::package()`.

## Seiten

| Seite | Paket | Einträge |
|---|---|---|
| Knoten | `MU_Garage.fng` | Visual, Performance (nur Karriere, führt auf die bisherige Übersicht der Leistungsteile) |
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
| Lackwahl-Menü `MU_GaragePaintMod.fng`: Karosserie, Felgen, Spoiler, Motorraum (nur wenn Motor-Tuning frei), Bremssättel (nur wenn Bremsen-Tuning frei), Endrohr (nur wenn Preiszeile 2 frei) | 0x50c0f0 **(V)** |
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

Einzelstücke ohne Zeile in 0x34a08 (Samantha, Junkman, Magazin) werden nicht angeboten; das Spiel versteckt sie über eine Namensliste in der Exe (0x4e2680), die hier nicht übernommen ist **(A)**.

### Aufkleber

| Regel | Quelle |
|---|---|
| Zonen: Frontscheibe, Heckscheibe, Türen, Seitenteile, Haube (Slots 20, 21, 22, 23, 24, 25, 19); Texturslot = 59 + (Zonenslot - 19) * 8 + Platz | 0x50fb00, 0x7066a0 **(V)** |
| Scheiben immer; Türen und Seitenteile nach Belohnung {0, 1, 2}, Haube nach {0, 1, 3} | 0x5101f0 **(V)** |
| Seitenteile und Haube haben zwei Layouts: Seitenteil 1 oder 2 Plätze, Haube 4 oder 8; Türen 6 Plätze, Scheiben 1 | 0x510980, 0x510f50 **(V)** |
| Anderes Layout als eingebaut: Rückfrage, dann Zone leeren | 0x510980 **(V)** |
| Haubenaufkleber nur auf der Serienhaube, sonst "Remove Custom Hood Now ?" | 0x5101f0 **(V)** |
| Marken: je Marke ein schwarzes und ein weißes Teil (Slot 58), Taste wechselt die Farbe; erster Eintrag "Remove Decal" | 0x511bf0, 0x512900 **(V)** |
| Angeboten: elf feste Marken, die Marke des Autoherstellers, nach dem Finale alle. Die übrigen kommen über Sponsorverträge | 0x511ff0, 0x51beb0 **(V)** |
| Kostenlos | kein Aufruf einer Zahlfunktion **(V)** |

## Spielstand

Neue, wahlfreie Zeilen in `nfsu-career.txt`: `parts` (Karriereauto), `owned` (Gekauftes), `ride <Auto>` (CUSTOMIZE RIDE), Werte als `slot:hash,...`. Ohne begonnene Karriere wird mit `active 0` gespeichert, damit die Autos aus CUSTOMIZE RIDE erhalten bleiben. Farben, Vinyls und Aufkleber sind Slots in denselben Zeilen (31 bis 34, 37 bis 57, 19 bis 25, 59 bis 114). Dazu kommen `paintlevels <Bits>` (gekaufte Farbstufen, Bit 0 = Stufe 2) und `style <Punkte>`. Alte Stände ohne diese Zeilen laden unverändert. Eine neue Karriere leert Karriereauto, Gekauftes und Farbstufen; die Style-Punkte bleiben.

## Darstellung

- **Tönung (V, Render 0x56dc30):** Das Material `WINDSHIELD` wird durch das Material des Teils ersetzt. Das gilt auch für Presets, die Slot 115 belegen.
- **Neon (V, 0x56a130 und 0x56f061..0x56f4xx):** Textur `<AUTO>_NEON` in einem zweiten Durchgang über das Schattengitter. Farbe aus `RED`, `GREEN`, `BLUE`, `ALPHA` des Teils, Puls zu `RED2` usw. mit |sin 4,7 t|, dazu ein Flackern der Deckkraft um eine Stufe. Mischart nach dem TPK-Record der Textur **(A)**.
- **Gegner:** Die Presets belegen Slot 115 (102 mit Tönung) und 116 (61 mit Neon), und `ApplyToRide` schreibt die Slots 0 bis 0x78 außer 19 (0x4b2a4b..0x4b2a57, **V**). Die Gegner haben beides also auch im Original; der Nachbau zeigt es seit dieser Karte.
- **Vorgabelack (A):** Ohne Wahl trägt ein Auto `GLOSS_L1_COLOR05`; in der Farbwahl gilt diese Farbe als eingebaut.
- **Lackwahl (A):** Die Farbfelder zeigen die doppelte Teilfarbe, weil die Pakettextur halbgrau ist.
- **Kamera (A):** vier eigene Blickwinkel (Orbit, vorn, hinten, Seite). Die Kameras je Kategorie des Spiels sind nicht gelesen.

## Tempo der Vorschau

Jedes markierte Teil baut das Auto neu auf (Geometrie lesen, Lackhaut mischen, neuer Texturspeicher). Gemessen auf dem Entwicklungsrechner mit der MIATA: rund 43 ms je Wechsel, beim ersten Mal 63 ms. Auf dem XP-Testrechner nicht gemessen; ruckelt das Blättern dort, hilft ein Zwischenspeicher für die Geometrie.

## Nicht nachgebaut

- **Style-Punkte verdienen.** Das Rennen vergibt noch keine (eigenes Feature). Im normalen Spiel bleiben deshalb alle Vinyls gesperrt, wie im Original bei null Punkten; CUSTOMIZE RIDE zeigt dann keinen Vinyleintrag.
- **Sponsormarken** bei den Aufklebern (Sponsorverträge fehlen) und die versteckten Einzelstücke (Namensliste 0x4e2680, 17 Namen, nur mit Freigabe).
- **Bremssattelfarbe:** wird gewählt und gespeichert, aber die Bremsen (Slot 16) zeichnet der Nachbau nicht. Das Motorraumteil (Slot 12) folgt dem Tuning nicht.
- Dass die Vinylliste nach dem Einbau zu den Ebenen zurückspringt, ist eine Annahme.
- **Breitbau und alle Teile der Stufe 4:** im Original nur als Junkman- oder Samantha-Preis zu bekommen, diese Bildschirme fehlen.
- **Rufsterne** (0x5a05b0): die Rechnung braucht die Exe-Tabelle 0x6ee3d8 (16 Zeilen zu 3 Werten, über der Tabellenregel, nur mit Freigabe). Die Sterne sind in der Garage ausgeblendet, die Turniersperre bleibt aus.
- CUSTOMIZE RIDE hat im Original am Knoten auch Performance und Presets (0x504be0); hier nur Visual, die Leistung wählt weiter die Übersicht der Autowahl (Taste C).
- Wertebalken, "Presets", Autotausch, der Film `04_GUM` beim ersten Besuch, der Hinweis auf neu Freigeschaltetes und das Stufensymbol in der Leiste.
- Die Straße bremst in Felgen- und Farbwahl nicht auf 1 km/h ab.
