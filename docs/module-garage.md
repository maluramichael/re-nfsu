# Modul garage: optisches Tuning (Karten 3519 und 3555)

CUSTOMIZE im Underground-Knotenpunkt und CUSTOMIZE RIDE im Hauptmenü führen in die Garage auf den Originalpaketen. Das Auto steht in 3D im Tunnel, die Vorschau folgt dem markierten Teil, Gekauftes steht im Spielstand, und das Auto fährt so ins Rennen.

Quellen: Caliko06-Klon (Commit `78f6fc3`), `docs/re/garage.md`, `docs/re/tuning.md`, `docs/re/car_assets.md`, Dekompilat `census/ghidra/decomp_0x4a6800_0x54c000.c` und `decomp_0x54c000_0x5f1800.c`; eigene Disassemblierung des Speicherabbilds; Daten aus `Global/GLOBALB.BUN` und `FrontEnd/FrontB.lzc`. **(V)** = im Code oder in den Daten gelesen, **(A)** = Annahme oder eigene Wahl.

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
| `engine/gfx/car_skin.*` | Teilefarben in der Lackhaut, gefärbte Radtextur |
| `engine/scene/car_model.*` | Tönung (115), Neon (116) und Teilefarben (37 bis 41) am Auto |
| `tests/test_parts_shop.cpp`, `tests/test_garage_screens.cpp`, `tests/test_livery.cpp`, `tests/test_car_trade.cpp` | Regeln, Spielstand, Weg durch die Pakete, Zusammenbau |

`FrontEndFlow` kennt nur `Screen::Garage` und `Screen::RideSelect` und reicht die Tasten weiter; welches Paket läuft, sagt `GarageScreens::package()`.

## Seiten

| Seite | Paket | Einträge |
|---|---|---|
| Knoten | `MU_Garage.fng` | Visual, Performance (nur Karriere, führt auf die Übersicht der Leistungsteile, von dort zu den [Marken](#brands-of-a-performance-part)), Trade In (nur Karriere, "Trading the career car") |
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

**Versteckte Einzelstücke (V, Karte 3524).** 17 Einzelstücke bietet die Vinylliste nie an, auch nicht freigeschaltet oder im Besitz: IsHiddenUnique 0x4e2680 vergleicht den Teilhash mit 17 Namen, und der Listenfilter 0x4e28d0 wirft sie vor jeder anderen Prüfung hinaus (`vinyl_hidden`). Die Namen sind Schlüssel, nicht Anzeigenamen: SAMANTHA, EDDIE, JUNKMAN, MELISSA, DDAY, CUSTOM11 (NISMO), CUSTOM24 (LOSTPROPHETS), CUSTOM27 (ROB ZOMBIE), CUSTOM28 (PETEY PABLO), CUSTOM29 (MYSTIKAL), CUSTOM30 bis 32 (EASTSIDERZ), CUSTOM33 bis 35 (SPONSOR 1 bis 3), CUSTOM37 (FUEL). Keines hat eine Style-Belohnung; eine Freischaltung für den Spieler gibt es also nicht, nur Preset-Autos tragen sie. Die zehn Samantha-Vinyls zeigt das Spiel erst nach dem Preis (zweite Liste 0x4e27e0, nicht übernommen); ohne Zeile in 0x34a08 erscheinen sie im Nachbau ohnehin nicht **(A)**.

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
| Every brand keeps its own colour while the page is open. The page opens on the brand last chosen with Accept, on any place, and every brand starts with white, also when its black decal is on the car | flag at +0xc of the entry: 0x511bf0, 0x512900; brand: 0x735754, 0x5122f1, 0x5129f8 **(V)** |
| Angeboten: elf feste Marken, die Marke des Autoherstellers, gekaufte Marken ([Decals of the bought brands](#decals-of-the-bought-brands)), nach dem Finale alle | 0x511ff0, 0x51beb0 **(V)** |
| Kostenlos | kein Aufruf einer Zahlfunktion **(V)** |

## Style-Punkte (Karte 3558)

Die Rennen vergeben Style-Punkte, die Vinyls freischalten. Quellen: Dekompilat `census/ghidra/decomp_0x401000_0x4a6800.c` (StyleItem 0x436070 bis 0x436ba0, MiscStyleManager 0x43f240 bis 0x43fbb0, Abrechnung 0x496f00, 0x49e9d0, 0x49f2e0, 0x49f8b0) und `decomp_0x4a6800_0x54c000.c` (HudStylePoints 0x4a8200, 0x4a83c0, 0x4a85e0, 0x4a87b0; 0x4acd20), Namen aus `census/names.tsv`, Windschatten aus `docs/re/ai_draft.md`; nachgelesen im Speicherabbild; Namen, Rennarten und Werte der Posten aus GLOBALB 0x34a07.

### Dateien

| Datei | Inhalt |
|---|---|
| `engine/game/style_points.h/.cpp` | Posten, Auslöser, Abrechnung und Verbuchung. Ohne Grafik, gefüttert mit einem `StyleFrame` je Physikschritt |
| `engine/game/race_simulation_style.cpp` | füllt den `StyleFrame` aus dem laufenden Rennen |
| `engine/hud/hud_model.cpp` | Summe und Meldungen im Rennen |
| `engine/frontend/race_results.*`, `post_race_screens.*` | Seiten `StyleAnimator.fng` und `RewardPopup.fng` |
| `app/post_race.cpp` | verbucht beim Verlassen der Ergebnisseiten |
| `tests/test_style.cpp` | Regeln mit eigenen Zeilen, Tabelle und ganze Rennen mit Spieldaten |

### Posten

31 Zeilen in GLOBALB 0x34a07, je Zeile Name, Rennarten (1 Rundkurs, 2 Drag, 4 Drift, 8 Sprint), laufend oder einmalig, Mindestdauer, Abbruchzeit, Grenze, Rate, Stufen und Höchstzahl. Die Werte liest die Engine zur Laufzeit. Die Zustandsmaschine ist die aus `drift/punkte-rennablauf-hud.md` 4.1. Die Posten laufen in jedem Rennen, nicht nur im Drift (0x430b36 und 0x430b82 stehen außerhalb der Drift-Abfrage, **V**).

| Posten | Auslöser | Mark |
|---|---|---|
| Powerslide | Schräglauf über 5 Grad, über 25 m/s, vier Räder am Boden; Stärke Tempo mal Schräglauf durch 20, höchstens 1 | **V** 0x43f8b0 |
| Hang Time | kein Rad am Boden, über 0,75 m hoch; beginnen nur aufrecht (0,8) und 0,5 s nach einem Stoß | **V** 0x43f550, Höhe über dem Stand **A** |
| 360 | zweimal 170 Grad nacheinander, Gierrate über 2 rad/s beim Beginn, dann über 1, vier Räder am Boden | **V** 0x43f9b0 |
| Near Miss | über 45 mph, ein Auto näher als 1,5 m mit mehr als 90 mph Unterschied, wieder weg (1,875 m) ohne Berührung; Stufe steigt je Mal, ein Autokontakt setzt sie zurück | **V** 0x43f630, Abstand = Lücke zwischen den Grundflächen **A** |
| Drafting | über 20 m/s und Windschatten über 0,25 | **V** 0x43fa90, 0x426300 |
| Shortcut | Zone Typ 9 in Fahrtrichtung, jede einmal | **V** 0x43fb50 |
| Hit Traffic (Abzug) | Stoß ab 5 gegen den Verkehr, Stärke Stoß durch 40 | **V** 0x43fbb0 |
| Clean Section, Clean Lap | je Abschnitt bzw. Runde ohne Stoß über 10; nach einem Stoß setzt der nächste aus und stellt die Stufe zurück. Der Abschnitt 0, den LOS ohne Überfahrt setzt (0x434b50), zählt nicht | **V** 0x43f430 |
| Lead Lap | Runde als Erster beendet | **V** 0x43f430 |
| Head Start | als Erster zwischen 1,0 und 1,5 s nach dem Start, mehr als ein Fahrer | **V** 0x43fa90 |
| NOS Purge | Nitrotaste im Countdown, nicht im Drift und im Drag | **V** 0x431c0f |
| Clean Race | alle Runden ohne Stoß über 10 | **V** 0x43f240 |
| Victory | Erster bei mehr als einem Fahrer; im Drift Erster der Wertung | **V** 0x43f240 |
| Time Bonus | Zeitfahrt unter dem Limit, je gesparte Sekunde | **V** 0x43f240, 0x43f210 |
| Totaled, Blown Engine | Drag: nimmt die ganze Summe wieder weg | **V** 0x43f240 |
| Drift: Bonus Zone, Wall Impact, Chained Drift, sieben Meilensteine | `drift/` 3.4 und 4.4 | **V** 0x43ef30, 0x43e310 |
| Best Lap, Leapfrog (zwei Zeilen) | Rennart 0 in der Tabelle, kommen nie vor | **V** Daten |

Die Stil-Summe ist die Summe der ganzzahligen Posten; der Driftposten selbst zählt nicht mit (0x43db30). Im Ziel kommen die Schlussposten, laufende gültige Posten werden gutgeschrieben, die übrigen verfallen (0x436b70).

### Anzeige im Rennen

`Style_Points_Title`, `SP_DATA` (Summe, blinkt bei Änderung), `SP_Trick_Point` und `SP_Trick_Type` aus den drei Rennanzeigen. Meldungen kommen nacheinander, einmalige Posten vor laufenden, Abzüge zuerst und rot, "+120x2" mit Stufe; jede steht 1 s, 0,5 s, wenn weitere warten (0x4a83c0 bis 0x4a87b0, **V**). Den Spielerschalter dafür (0x42ea07, Bit 0x400) hat der Nachbau nicht, die Anzeige ist immer an **(A)**.

### Nach dem Rennen

- Reihenfolge wie 0x49e100: Ergebnis, Style-Punkte, Belohnungen, PostRaceMenu. `StyleAnimator.fng` erscheint nur mit einer Summe ungleich 0 (0x49e0b0, **V**): Posten laufen nacheinander ein, dann Faktor und Rennsumme; der Balken zeigt den Punktestand durch die nächste Schwelle (0x49f690). 0,6 s je Posten **(A)**.
- Je neuer Zeile der Belohnungstabelle erscheint `RewardPopup.fng` mit "Style Reward" und dem Text aus Zeile +0x1c (0x49e9d0, **V**).
- Verbuchung (0x496f00, **V**): Profil += ganzzahliger Ruf (mindestens 1) mal Summe, nur wenn größer 0, in der Karriere wie im Schnellrennen, beim Verlassen der Ergebnisse. Neustart und Abbruch im Pausemenü verbuchen nichts.
- Der Ruf sind die Rufsterne des gefahrenen Autos (über RideInfo in +0x738, 0x4b4bd0 und 0x4ace67, **V**), siehe "Rufsterne".

### Abweichungen

- Stöße sind die Stoßbeträge der eigenen Kontaktrechnung; die Grenzen 5, 10 und 40 gelten dafür unverändert **(A)**.
- Wird das Auto zurückgesetzt, verfällt ein laufender Sprung (eigene Regel): sonst wäre ein Sturz durch die Welt Hang Time.
- Der zweite Auslöser für Victory beim Rennende ohne Zielankunft (0x43c2ef) ist nicht nachgebaut.

## Rufsterne (Karte 3524)

`game/car_reputation`, Rechnung nach 0x5a05b0 **(V)**. Die Tabelle 0x6ee3d8 nennt 16 Zeilen {Preisart, Slot, Merker}, die Punkte je Stufe stehen in der Preisliste FrontB 0x34a01 ab +0x10. Die Zeilen 0 bis 15 decken dieselben Slots und Preisarten ab wie `visual_price_row`.

| Regel | Quelle |
|---|---|
| Punkte S: je Zeile die Punkte der Stufe des eingebauten Teils. Stock parts give nothing, except the paint: every car leaves the factory with a gloss paint of level 1 (CarTypeInfo +0xc5c), which is 30 points and one lit field | 0x5a0798, 0x4acc5b, 0x4c4294 **(V)** |
| Vinyls: die höchste Stufe der vier Ebenen; Aufkleber: nach dem Platz (Slots 59 bis 64 Stufe 3, 83 bis 112 Stufe 2, 67 bis 80 Stufe 1). Beide Preisarten haben in den Daten 0 Punkte | 0x5a065b, 0x5a06e6 **(V)** |
| Summen A, B, C: Punkte der Stufe 1, 2, 3 aller Zeilen mit dem passenden Merker. In den Daten 310, 720, 1200 | 0x5a05f0 **(V)** |
| Sterne: unter A 2 S / A, unter B 2 + 2 (S - A) / (B - A), sonst 4 + (S - B) / (C - B), höchstens 5 | 0x5a07fa **(V)** |
| Faktor der Style-Punkte: abgerundete Sterne, mindestens 1 | 0x496f00 **(V)** |
| Turniere verlangen Sterne des Karriereautos (Event +0x18: 14 und 20 einen, 30, 38 und 48 zwei, 66, 69, 80 und 92 drei, 102 vier). Geprüft beim Annehmen im Briefing, vor den anderen Sperren | 0x4c5f20, 0x4c60ab **(V)** |
| Meldung 0x710de2c6 bei einem Stern, sonst 0x92ca3bd9 mit der Zahl | 0x4c6186 **(V)** |
| Shown on every screen over `GarageMain.fng` and in every mode, not only in the career: star i from i stars on, ten fields from 0.15, 0.25, ... towards the next star. `Rep_X1` to `Rep_X5` get the colour of the factor that counts. Stars have 0.75 times the size of their picture, the highest one reached and its factor 0.9 | 0x4b061c, 0x4b0fd0 **(V)** |

Eigene Annahmen: Die Garage zeigt die Wertung mit dem markierten Teil; das Spiel wechselt zwischen eingebaut und Vorschau. `-event-id` prüft nichts.

Alle verlangten Sterne sind mit den bis dahin freien Teilen erreichbar (Test `reputation_tournament_lock`). Wie im Original gibt es für fehlende Sterne kein Safety Race (0x5a2040 fragt nur die Leistungsteile): Wer kein Geld mehr hat und nur noch gesperrte Turniere offen sieht, hängt.

Das ist das Original, keine Lücke des Nachbaus (Karte 3595, am Code geprüft): `IsPlayerStuck` (0x5a2040) ist nur wahr, wenn kein anderes Event offen ist und die fehlenden Leistungsteile mehr kosten als das Bargeld. Sind alle freien Teile gekauft (Summe 0) und fehlen nur Sterne, ist es nie wahr, und die Sterne prüft allein das Briefing (0x4c5f20). In der Funktionsliste der Exe gibt es kein Verkaufen von Teilen und kein Wiederholen gewonnener Events; Geld kommt nur aus Siegen und Safety Races. Wer vor lauter gesperrten Turnieren steht, hat im Original keinen Ausweg, und der Nachbau lässt es so (Tests `career_locks_and_safety_race`, `reputation_tournament_lock`).

## Spielstand

Neue, wahlfreie Zeilen in `nfsu-career.txt`: `parts` (Karriereauto), `owned` (Gekauftes), `ride <Auto>` (CUSTOMIZE RIDE), Werte als `slot:hash,...`. Ohne begonnene Karriere wird mit `active 0` gespeichert, damit die Autos aus CUSTOMIZE RIDE erhalten bleiben. Farben, Vinyls und Aufkleber sind Slots in denselben Zeilen (31 bis 34, 37 bis 57, 19 bis 25, 59 bis 114). Dazu kommen `paintlevels <Bits>` (gekaufte Farbstufen, Bit 0 = Stufe 2), `brands <Hash>,...` (gekaufte Marken) und `style <Punkte>`. Alte Stände ohne diese Zeilen laden unverändert. Eine neue Karriere leert Karriereauto, Gekauftes und Farbstufen; die Style-Punkte bleiben.

## Darstellung

- **Tönung (V, Render 0x56dc30):** Das Material `WINDSHIELD` wird durch das Material des Teils ersetzt. Das gilt auch für Presets, die Slot 115 belegen.
- **Neon (V, 0x56a130 und 0x56f061..0x56f4xx):** Textur `<AUTO>_NEON` in einem zweiten Durchgang über das Schattengitter. Farbe aus `RED`, `GREEN`, `BLUE`, `ALPHA` des Teils, Puls zu `RED2` usw. mit |sin 4,7 t|, dazu ein Flackern der Deckkraft um eine Stufe. Mischart nach dem TPK-Record der Textur **(A)**.
- **Gegner:** Die Presets belegen Slot 115 (102 mit Tönung) und 116 (61 mit Neon), und `ApplyToRide` schreibt die Slots 0 bis 0x78 außer 19 (0x4b2a4b..0x4b2a57, **V**). Die Gegner haben beides also auch im Original; der Nachbau zeigt es seit dieser Karte.
- **Vorgabelack (A):** Ohne Wahl trägt ein Auto `GLOSS_L1_COLOR05`; in der Farbwahl gilt diese Farbe als eingebaut.
- **Lackwahl (A):** Die Farbfelder zeigen die doppelte Teilfarbe, weil die Pakettextur halbgrau ist.
- **Kamera (A):** vier eigene Blickwinkel (Orbit, vorn, hinten, Seite). Die Kameras je Kategorie des Spiels sind nicht gelesen.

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

Assumptions **(A)**: the list follows the car table; the question starts on Cancel; the 3D car stays the new one on the performance screens. Not built: the HONDA name of the INTEGRA in other regions (0x4c3341).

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
| Outside the career | the same page, only the question whether to install, the brand counts as well | 0x50be82 |

The brand of a turbo picks its sound ([module-audio.md](module-audio.md)). There is one per car, not one per level. The save keeps it in the optional line `turbobrand`.

Different from the original: the quick race and CUSTOMIZE RIDE have no such page, their levels are set in the overview.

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

The rebuild keeps the hashes in `Garage::brands` and in the optional line `brands <hash>,<hash>` of the save. The table of the program is not copied: `engine/game/decal_brands.*` goes from the name of the brand in the language file (`BRAND_NN`) to its decals. That works in every Western language and in Korean. Kumho and Wilwood are in packages, but the game has no decals of them. Parts bought before this line existed open nothing, the save does not say which package they were.

`GENERA` (19) stands for TYC in the table of the program. No package has it and TYC is open anyway, so the rebuild leaves it out.

## Nicht nachgebaut

- Die erste Freischaltung liegt bei 5000 Style-Punkten; bis dahin zeigt CUSTOMIZE RIDE keinen Vinyleintrag.
- **Engine bay:** its part (slot 12) does not follow the tuning.
- Dass die Vinylliste nach dem Einbau zu den Ebenen zurückspringt, ist eine Annahme.
- **Wide body and all parts of level 4:** built, they come from TJ and Samantha ([frontend/reward-screens.md](frontend/reward-screens.md)).
- CUSTOMIZE RIDE hat im Original am Knoten auch Performance und Presets (0x504be0); hier nur Visual, die Leistung wählt weiter die Übersicht der Autowahl (Taste C).
- "Presets", der Hinweis auf neu Freigeschaltetes und das Stufensymbol in der Leiste.
- Die Straße bremst in Felgen- und Farbwahl nicht auf 1 km/h ab.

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
