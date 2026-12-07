# Modul garage: optisches Tuning (Karte 3519)

CUSTOMIZE im Underground-Knotenpunkt und CUSTOMIZE RIDE im Hauptmenü führen in die Garage auf den Originalpaketen. Das Auto steht in 3D im Tunnel, die Vorschau folgt dem markierten Teil, Gekauftes steht im Spielstand, und das Auto fährt so ins Rennen.

Quellen: Caliko06-Klon (Commit `78f6fc3`), `docs/re/garage.md`, `docs/re/tuning.md`, `docs/re/car_assets.md`, Dekompilat `census/ghidra/decomp_0x4a6800_0x54c000.c` und `decomp_0x54c000_0x5f1800.c`; eigene Disassemblierung des Speicherabbilds; Daten aus `Global/GLOBALB.BUN` und `FrontEnd/FrontB.lzc`. **(V)** = im Code oder in den Daten gelesen, **(A)** = Annahme oder eigene Wahl.

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/game/car_customization.h/.cpp` | `Garage`: gewählte Teile je Slot (Karriereauto, je Auto für CUSTOMIZE RIDE), Gekauftes, Zeilen im Spielstand |
| `engine/game/parts_shop.h/.cpp` | `PartsShop`: Angebot, Preis, Sperre, Vorschau, Kauf und Einbau. Ohne Grafik |
| `engine/frontend/garage_screens.h/.cpp` | `GarageScreens`: die Seiten der Garage auf den Paketen, Tasten, Rückfrage |
| `engine/scene/car_model.*` | Tönung (Slot 115) und Neon (Slot 116) am Auto |
| `tests/test_parts_shop.cpp`, `tests/test_garage_screens.cpp` | Regeln, Spielstand, Weg durch die Pakete, Zusammenbau aller angebotenen Teile |

`FrontEndFlow` kennt nur `Screen::Garage` und `Screen::RideSelect` und reicht die Tasten weiter; welches Paket läuft, sagt `GarageScreens::package()`.

## Seiten

| Seite | Paket | Einträge |
|---|---|---|
| Knoten | `MU_Garage.fng` | Visual, Performance (nur Karriere, führt auf die bisherige Übersicht der Leistungsteile) |
| Visual | `MU_GaragePartsChooseVisual.fng` | Body, Rims, Accessories, Paint |
| Karosserie | `MU_GaragePartsCategoryVisual.fng` | Frontstoßstange, Heckstoßstange, Schweller, Spoiler, Haube, Dachhutze |
| Zubehör | `MU_GarageAccessoriesCategory.fng` | Neon, Scheinwerfer, Rückleuchten, Endrohr, Scheibentönung |
| Felgenmarken | `MU_GarageRimsBrandBrowser.fng` | die sieben Marken aus Slot 118 |
| Teileliste | `MU_GaragePartsBrowser.fng` | Teile der Kategorie, Name, Preis, Schloss |
| Lackwahl | `PC_ColorPicker.fng` | GLOSS, METALLIC, PEARL |

Symbole sind die Texturen `BROWSER_*`, `VISUAL_PART_*` und `VISUAL_RIMS_BRAND_*` aus FrontB.lzc, die Beschriftungen Sprachtexte der Konstruktoren (0x504be0, 0x505780, 0x506210, 0x512d10) **(V)**. Unter jeder Seite außer der Lackwahl liegen `GarageMain.fng` und `MU_HorizontalBrowserBack.fng`.

Tasten: Pfeile wählen, Enter öffnet oder kauft, Rücktaste zurück (verwirft die Vorschau, 0x504890). C wechselt in der Lackwahl die Lackart (im Spiel zwei eigene Controllertasten) und stellt am Knoten von CUSTOMIZE RIDE das Auto auf Serie ("Change to stock").

## Regeln

- **Angebot (V, 0x507540):** Teile des Autos aus der Teile-Datenbank, bei Endrohren dazu die aus `EXHAUST`, bei Tönung und Neon die geteilten Teile. Spoiler mit der Marke `NOHATCHBACK` fehlen bei den CarTypeInfo-Indizes 0, 1 und 5.
- **Felgen (V, 0x50e7c0 und Daten):** nur die Ausführung, deren `OUTER_RADIUS` dem Reifenmaß des Autos entspricht (CarTypeInfo +0xdc, 23 bis 26 Zoll). Damit ist auch der offene Punkt "Felgenradius" aus `module-car_visual.md` erledigt: die Felgen werden nicht skaliert, sondern passend gewählt. Das Serienrad steht in jeder Markenliste vorn **(A)**.
- **Preis (V, 0x5a03d0, 0x5a08f0):** Preisliste FrontB 0x34a01, Zeile je Slot, Stufe 1 bis 3. Serienteile kosten nichts. Gekauftes wird nur einmal bezahlt.
- **Sperre (V, 0x5a1550):** Eine Stufe ist frei, wenn kein Event sie als Belohnung nennt oder das nennende Event gewonnen ist; nach dem Finale ist alles frei. Der Browser kennt Sonderfälle für einzelne Stufen (0x507831), die mit den Daten nichts ändern, weil kein Event diese Stufen als Belohnung führt.
- **Kauf (V, 0x508620, 0x5089b0):** Reicht das Geld nicht, erscheint "Your bankroll is too low to buy this part"; sonst die Rückfrage "Install this part now?" (Rücktaste = nein).
- **CUSTOMIZE RIDE (V, `[0x745e40]` = 2):** kostenlos, Teile über Stufe 1 nur nach dem Finale oder wenn schon gekauft; Lack nach den Sperren der Karriere. Jedes Auto behält seinen eigenen Stand, das Schnellrennen fährt damit.

## Spielstand

Neue, wahlfreie Zeilen in `nfsu-career.txt`: `parts` (Karriereauto), `owned` (Gekauftes), `ride <Auto>` (CUSTOMIZE RIDE), Werte als `slot:hash,...`. Ohne begonnene Karriere wird mit `active 0` gespeichert, damit die Autos aus CUSTOMIZE RIDE erhalten bleiben. Alte Stände ohne diese Zeilen laden unverändert. Eine neue Karriere leert Karriereauto und Gekauftes.

## Darstellung

- **Tönung (V, Render 0x56dc30):** Das Material `WINDSHIELD` wird durch das Material des Teils ersetzt. Das gilt auch für Presets, die Slot 115 belegen.
- **Neon (V, 0x56a130 und 0x56f061..0x56f4xx):** Textur `<AUTO>_NEON` in einem zweiten Durchgang über das Schattengitter. Farbe aus `RED`, `GREEN`, `BLUE`, `ALPHA` des Teils, Puls zu `RED2` usw. mit |sin 4,7 t|, dazu ein Flackern der Deckkraft um eine Stufe. Mischart nach dem TPK-Record der Textur **(A)**.
- **Gegner:** Die Presets belegen Slot 115 (102 mit Tönung) und 116 (61 mit Neon), und `ApplyToRide` schreibt die Slots 0 bis 0x78 außer 19 (0x4b2a4b..0x4b2a57, **V**). Die Gegner haben beides also auch im Original; der Nachbau zeigt es seit dieser Karte.
- **Vorgabelack (A):** Ohne Wahl trägt ein Auto `GLOSS_L1_COLOR05`; in der Lackwahl gilt diese Farbe als eingebaut und kostenlos.
- **Lackwahl (A):** Die Farbfelder zeigen die doppelte Teilfarbe, weil die Pakettextur halbgrau ist.
- **Kamera (A):** vier eigene Blickwinkel (Orbit, vorn, hinten, Seite). Die Kameras je Kategorie des Spiels sind nicht gelesen.

## Tempo der Vorschau

Jedes markierte Teil baut das Auto neu auf (Geometrie lesen, Lackhaut mischen, neuer Texturspeicher). Gemessen auf dem Entwicklungsrechner mit der MIATA: rund 43 ms je Wechsel, beim ersten Mal 63 ms. Auf dem XP-Testrechner nicht gemessen; ruckelt das Blättern dort, hilft ein Zwischenspeicher für die Geometrie.

## Nicht nachgebaut

- **Vinyls und Aufkleber.** Die Darstellung kann sie (Presets), die Menüs fehlen: Aufkleber laufen über Zone, Größe, Platz und Marke, Vinyls über Ebene, Gruppe und vier Farben, mit eigenen Freischaltungen (Belohnungsart 1, 0x4e62b0 nicht gelesen).
- **Teilefarben** (Spoiler, Felgen, Bremssattel, Endrohr, Motorraum, Slots 37 bis 41): die Lackhaut schreibt die Platzhalterfarben noch nicht zurück (`module-car_render.md`).
- **Breitbau und alle Teile der Stufe 4:** im Original nur als Junkman- oder Samantha-Preis zu bekommen, diese Bildschirme fehlen.
- **Rufsterne** (0x5a05b0): die Rechnung braucht die Exe-Tabelle 0x6ee3d8 (16 Zeilen zu 3 Werten, über der Tabellenregel, nur mit Freigabe). Die Sterne sind in der Garage ausgeblendet, die Turniersperre bleibt aus.
- CUSTOMIZE RIDE hat im Original am Knoten auch Performance und Presets (0x504be0); hier nur Visual, die Leistung wählt weiter die Übersicht der Autowahl (Taste C).
- Wertebalken, "Presets", Autotausch, der Film `04_GUM` beim ersten Besuch, der Hinweis auf neu Freigeschaltetes und das Stufensymbol in der Leiste.
- Bremsscheiben (Slot 16) und Motorraumteil (Slot 12) aus dem Leistungstuning.
- Die Straße bremst in Felgen- und Lackwahl nicht auf 1 km/h ab.
