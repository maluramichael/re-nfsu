# Frontend: Bildschirme der Karriere

## RACE MAP (06.12.2026)

`MU_UG_MapScreen.fng` liegt über `MU_TrackMapScroller.fng`. Beide Pakete enthalten nur Platzhalter, den Inhalt setzt der Spielcode. Ohne ihn stand ein gelber Verlauf über dem Bild (die gelb getönten Linienobjekte `TrackEffect`/`SprintEffect` ohne Textur) und oben Sternchen (`GenericPlaceholder.tga`). Gelesen an der Disassembly des eigenen Abbilds und am Dekompilat des Caliko06-Klons (Commit `78f6fc3`, `census/ghidra/decomp_0x4a6800_0x54c000.c`).

- **Kartentexturen** liegen in `Global/DYNTEX.BIN`. Geladen werden nur die Namen mit `TRACK_`, `SPRINT_TRACKS_BACK` und `DRIFT_TRACKS_BACK`.
- **Welches Bild** (0x4b92a0): Strecke unter 1100 und 1200 bis 1299 `TRACK_<id>`; Sprints 1101, 1102, 1106 bis 1109 `SPRINT_TRACKS_BACK2`, die übrigen 11xx `SPRINT_TRACKS_BACK`; Drift 1300 bis 1304 `DRIFT_TRACKS_BACK`, ab 1305 `DRIFT_TRACKS_BACK2`. Die Linie ist immer `TRACK_<id>_SPLINE` (0x4bbd3d).
- **Welche Objekte** (0x4bb5d0, 0x4bba40, 0x4bb8f0, 0x4bb980): anfangs sind alle vier aus; Strecken mit Modusmaske Bit 2 (Sprint) zeigen `SprintImage` und `SprintEffect`, alle anderen `TrackImage` und `TrackEffect`; die Linie spielt "Pulse". Strecke ist die erste Etappe des gewählten Events (Event +0x78).
- **Symbolreihe** (Liste 0x4c4a60, FEListBox 0x4f8370 bis 0x4f8b80): `master_thumb` und alle `thumb` sind aus, je offenem Event trägt ein `thumb` das Bild `MODE_ICON_<Art>` bzw. `..._TOURNAMENT` (0x4c4920). Das gewählte steht an der Stelle von `master_thumb`, die Nachbarn eine Breite (128) daneben. Größe 1 - |x| / 320, Unterkante fest, Alpha mal Größe hoch drei, sichtbar nur bis |x| = 200.
- **Runden** nur bei Rundkurs, Drift und Knockout (0x4c4c60).
- "Incoming Message" und "Accept Message" unten wechseln aus den Paketskripten, das ist so vorgesehen (Handler 0x4c4f50 startet dieselben Skripte).
- **Scrolling and pulse** (NFS-6431, `frontend/icon_row`): the first selection of a list jumps (0x4f8960), every later one scrolls there in half a second (0x4f8910) along a Hermite spline (0x593ec0) that keeps the speed of a scroll still running. The selected icon pulses in size (98.5 to 100 %) and alpha (half to full), 0x4f89d0 advances the timer by 0.03 per frame (0x6ccc58). **Assumption:** 60 frames per second, the engine pulses by time. The shop rows and the car lists use the same row. Tests: `frontend_race_map_pulse`, `frontend_race_map_scroll`, `frontend_car_row`.
- **Noch nicht:** Cash und Eintrittsgeld (Objekte fehlen im PC-Paket).
- **Tests:** `frontend_race_map`.

## Willkommenstext (10.12.2026, Karte 3367)

GO UNDERGROUND ohne Karriere im Profil öffnet wie im Original (Handler 0x4b3513..0x4b35b6) zuerst `MU_UG_Explained.fng` (Bildschirm 0x4b38d0, Tastenbehandlung 0x4b37d0). Das Paket hat `TheText` (Sprachtext "Welcome to Underground Mode!..."), `Accept_button` und `Backbutton`; der Fokus startet auf Accept. Accept startet den Prolog, Exit oder Zurück geht ins Hauptmenü ohne Karriere. Mit gewonnenem Event 0 bleibt es beim direkten Knotenpunkt. Der Autopilot drückt Accept. Test: `nfsu_test career_welcome`.

## Prolog und erstes Auto (10.12.2026, Karte 3367)

Ablauf nach dem Original (Handler 0x4b3513, `StartRaceFromEvent` 0x4b5df0, `MU_UG_NewCareerFMV` 0x4e8180, `MU_UG_NewCareerExtroFMV` 0x4e86d0, `ChooseCareerCar` 0x4c3db0): Accept im Willkommenstext legt die Karriere an (`Career::begin_prolog`: alles zurück, Event 0 gestartet, noch kein Auto) und meldet über `take_career_start()` das Rennen. `app/menu_mode` zeigt den Film `01_DAY` und fährt Event 0 (Strecke 1003, zwei Runden) über den allgemeinen Karrierepfad. Das Spielerauto erzwingt das Event (`CareerEvent::forced_car`, EventDesc +0xd0, ein Preset mit Anbauteilen); `career_entrants` setzt es ein, `career_race_request` reicht seine Teile ans Rennen. Nach dem Rennen läuft der Film `02_FAN_S` bei Sieg (im Prolog mit Suffix `_S`, `story_won_film` in `app/post_race`), bei Niederlage der Name ohne Suffix; dann der Hauptbildschirm der Karriere (`CareerScreens::hub`): nach einem Sieg ohne Auto `MU_UG_ChooseCareerCar.fng` (`Screen::UgChooseCar`), nach einer Niederlage das Hauptmenü, sonst der Knotenpunkt.

Autowahl: Pfeile links und rechts blättern durch die Autos, die frei oder freigeschaltet sind und höchstens so viel kosten wie das Bargeld (0x4c42d0 leaves out locked cars; it has no cash filter, that one is ours); `CarCost` zeigt "Cost:" und den Preis; Accept bucht das Auto (`Career::buy_car`, wie `Career::BuyCar` 0x5a2540) und geht in den Knotenpunkt, Zurück tut nichts, weil das erste Auto fehlt. Der Entwicklerschalter des Originals ([0x735e74]) heißt hier `FrontEndFlow::set_skip_prolog`: GO UNDERGROUND legt die Karriere dann wie vorher ohne Prolog an (Tests). Der Autopilot spielt den Prolog wie ein Mensch. Tests: `nfsu_test career_prolog`, `autopilot_menus`.

Das Wort [0x76026c] (Suffix `_E` statt `_S`) heißt "Karriereauto vorhanden" ([reward-screens.md](reward-screens.md)). Offen: Verhalten nach verlorenem Prolog im Original (hier Hauptmenü, die Karriere bleibt mit Event 0 im Status verloren, GO UNDERGROUND zeigt wieder den Willkommenstext), Untertitel (`SubTitleString`).

## Statistik (10.12.2026, Karte 3367)

`frontend/stats_screen`: STATISTICS im Hauptmenü und im Knotenpunkt öffnet `MU_UG_StatsScreen.fng` (StatsScreen 0x4ea210, Seitenzeilen 0x4ea560..0x4ea98b). Fünf Seiten, Links und Rechts blättern, Zurück geht dorthin, woher der Bildschirm geöffnet wurde. Überschrift im Objekt `0xa9205bd8`, Zeilen `STATSTYPE_DATA_nn` (Beschriftung aus der Sprachdatei) und `STATS_DATA_nn` (Wert, `%d`; die Strecke `%3.2f`):

| Seite | Zeilen |
|---|---|
| CIRCUIT, SPRINT, DRIFT | Starts, Wins, Style Points der Art |
| DRAG | Starts, Wins, Style Points, Times Totaled |
| GLOBAL | Starts, Wins, Losses, Overall Win Percentage, Total Mileage, Total Style Points |

Die Gewinnquote ist Siege durch Starts mal 100, abgeschnitten (0x4ea8e1..0x4ea911). Die Strecke rechnet Meter mal 0,001 (km), in Meilen mal 0,6213 (0x4ea92f; hier gilt die Option Speedometer units mph als Meilen, die Zuordnung des Optionsbytes `0x7588e0` ist nicht belegt).

Die Zähler des Originals liegen bei 0x7681a8..0x768204 und werden von keiner Stelle mit absoluter Adresse geschrieben, nur der Bildschirm liest sie. Wann das Original zählt, ist deshalb nicht belegt. Die Engine zählt einmal je beendetem Rennen (`game/race_stats.h`, `PostRace`): ein Start, ein Sieg bei Platz 1 (im Drift ein Sieg der Wertung), die Style-Punkte des Rennens nach Ruf, ein Totalschaden im Drag und die Strecke des Spielers (`RaceSimulation::player_meters`). Ein neu gestartetes Rennen zählt nicht doppelt. Die Zähler stehen als Zeile `stats` im Karrierestand (alte Stände ohne sie laden mit Nullen). Test: `nfsu_test stats_`.

## Rangliste (09.12.2026, Karte 3367)

`frontend/rank_screen`: RANKINGS im Knotenpunkt und die Meldung nach dem Finale öffnen `MU_UG_RankScreen.fng` (Konstruktor 0x4e9ce0, Show 0x4e9e90, Tasten 0x4ea090; Dekompilat im Caliko06-Klon, `census/ghidra/decomp_0x4a6800_0x54c000.c`). Vier Seiten (Links, Rechts; Pfeile `mouse_over_L` und `mouse_over_R` an den Enden aus), Überschrift je Seite ist der Sprachtext aus der Tabelle 0x6fa18c im Objekt `RaceMode_DATA` (Seite 1 Circuit, Seite 2 Drag, die beiden anderen nicht angesehen).

Jede Seite zeigt zehn Plätze (`RANK_DATA_nn`, `PLAYERNAME_DATA_nn`). Die Namen stammen aus der Fahrertabelle in `FrontB.lzc`, Chunk 0x34a03 (`assets/character_roster.h`, Caliko06 `docs/re/assets.md`): 64 Namen zu 12 Byte, dann je Event 44 Byte mit vier Listen zu zehn Fahrernummern (Reihenfolge der Kategorien 0, 2, 3, 1). Die Zeile wählt das höchste gewonnene Event, das kein Safety Race ist (`Career::last_won_event`, 0x5a2690; das Finale 113 nimmt die Zeile 0x70). Platz 1 steht in der Liste zuletzt. Der Spieler steht auf dem Platz, den der beste Sieg der Kategorie unter den Events der Art 6 bringt (`+0x34` Kategorie, `+0x36` Platz, `Career::url_rank`, 0x5a1340); ohne Sieg fehlt er in der Liste und `UNRANKED_GROUP` zeigt unter ihr seinen Namen. Die Spalte `CARNAME_DATA_nn` füllt das Original nicht.

MAGAZINES im Knotenpunkt steht im Abschnitt Magazine. Test: `nfsu_test rank_`.

## Abspann (07.12.2026, Karte 3542)

`frontend/credits_screen`: OPTIONS, CREDITS zeigt `Credits.fng`. Die Zeilen sind `CREDITS_LINE_00000` bis `00999` aus den Sprachtexten, ohne 766 bis 781 (0x4d6f40). Sie laufen von y = 240 mit 30 Einheiten je Sekunde nach oben (0x6b6ae4) und verschwinden über y = -250 (0x6ccc84). Vorsilben `$HEADERBIG$` und `$HEADERSMALL$` sind Überschriften (Farbe 0xa0cfe9f2, Namen 0xc8549ab4). Die Objekte `NameLine` des Pakets sind der Vorrat an Textfeldern. Zeilenabstände sind eigene Werte.

Nach dem Finale zeigt das Original (Event 113): Film `19_FIN` (`MU_UG_NewCareerExtroFMV.fng`), dann das Untergrundmenü mit dem Glückwunschdialog (0xb0e803e8), nach OK `MU_UG_RankScreen.fng`. Den Abspann startet es dort nicht von selbst; er liegt nur unter OPTIONS, CREDITS (0x4d4610). Nach OK kommt die Rangliste (Abschnitt "Rangliste"), von dort führt Zurück in den Knotenpunkt, ohne die Meldung noch einmal zu zeigen.

## Magazine

- 27 Plätze (Tabelle 0x744aa0, `game/magazines.h`): `MAGAZINE_RACE_1..11` auf 0..10 (Belohnung Art 1 von 11 Events), `MAGAZINE_TASK_1..16` auf 11..26: Leistungsstufen 1..3 (TASK_1..3), erster Rufstern (4), Optikstufen (5..8), Streckenrekorde (9..12), Online-Ruf (13..16, ohne Server unerreichbar).
- TASK_1..4 werden beim Betreten des Knotenpunkts geprüft: alle neun Leistungspfade auf der Stufe (0x51aed0), Rufsterne des Karriereautos mindestens 1 (0x51b382).
- Ein Sieg trägt die Belohnung ein und merkt sie zum Zeigen vor (Spielstandzeile `magazines`). Vor dem Knotenpunkt kommt `MU_UG_MagazineGiveth.fng` mit Name und Kurztext.
- Die Sprachschlüssel sind ein gemeinsamer Anfang plus Nummer; nur `RACE_3` und `TASK_13` haben im Original den Namen vertauscht (0x6fa120).
- `MagazineCover` im Giveth-Paket ist ein Text: Label 0x731eeb7b "Hot off the press!" (0x4c90c4 über 0x495f00). Die Titelbilder (`MagCover01/02` 313x393, `MagThumb01..08` 140x60) liegen in `MU_UG_MagazineScreen.fng`.
- Titelbild (12.12.2026, gebaut): "View Magazine" (Accept im MAGAZINES-Bildschirm, 0x4e982c) zeigt bei einem gewonnenen Magazin `DummyMagazine.fng` mit Ton 4, sonst Ton 7. Zurück (nur diese Taste, 0x513c90) führt in die Liste, die wieder beim ersten Magazin beginnt. Die Bilder liegen in `FrontEnd/MAGAZINE_TEXTURES.BIN`: `MagazineBack` ist die Hintergrundtextur des Satzes, `MagazineFront` der Zeitschriftenkopf, `MagazineChick` das Model (0x51bc80). Die Schlagzeile `MagazineText` (0x513f92) bleibt leer: in allen 30 Sätzen der Tabelle 2 sind beide Texte und die Flags +0x8c, +0x90 null.
- Eingabe MAGAZINES (0x4e9740..0x4e9c19): Blättern in Zweierschritten, `+0x40` Zelle 0..7 im Raster zwei Spalten mal vier Zeilen (gerade links, ungerade rechts), `+0x44` erster sichtbarer Eintrag, Anzahl 27 (+0x4c). Links/rechts wechseln die Spalte (0x40 xor 1), hoch/runter eine Zeile (±2), am Rand blättert die Liste um zwei (bis `Anzahl - 7`), Ton 0/1/2/3 je Richtung, 7 am Ende. Der Ton 5 gehört zu Zurück (Sprung in den Knotenpunkt, 0x6c2ba0), der Ton 4 zu Accept.
- MAGAZINES-Bildschirm (`frontend/magazine_screen`, 12.12.2026): Zeichnen 0x4e8d90 (Nummern `0%d`/`%d`, `Mag_Icons_Header_0n` gewonnen, sonst `locked_icon_0n`, Cursor `Cursor0n` 0x4e8b10, Titel und Kurztext der Auswahl, gesperrt 0xd1431c0b und 0x4207c198), Tasten 0x4e9730 (Pfeiltöne 0 bis 3, Ton 7 rechts und unten am Listenende). Auf der letzten Seite (ab Platz 21) ist die achte Zelle leer, die Auswahl rückt auf die siebte; `mouse_over_U` und `mouse_over_D` verschwinden an den Enden. Vorschaubild je Platz: Textur `MAG_ICONS_<Marke>`; das Original verdrahtet sie je Platz (ab 0x691740), der Nachbau liest die Marke aus dem Variantennamen in Tabelle 6 (`MODIFIED_MAG_1`, `SPORT_COMPACT_CAR_1`, `CHROM_AND_FLAMMEN_1`, `TURBO_1`, `HOT4S_1`, `MAXI_TUNING_1`, ...) statt sie je Platz zu speichern. Die 14 Paare aus Stamm und Marke in `game/magazine_cover.cpp` sind von Hand nach dem Namen zugeordnet (die Stämme über ihren Hash gegen Tabelle 6 gefunden) und für die Plätze 0 bis 25 gegen die Zuordnung der Exe geprüft. Die Pfeile ändern sich wie im Original nur bei Hoch und Runter ohne Blättern. Test: `nfsu_test magazine_screen`.
- Zeichenreihenfolge der Titelseite (12.12.2026): Es gibt keine eigene Szene. `DummyMagazineBack.fng` (Bild `MagazineBack` und Rahmen) wird direkt nach `BeginScene` gezeichnet (0x4f5e90, gerufen bei 0x4017fe und 0x409e85), darüber das Auto, darüber `DummyMagazine.fng` (schwarze Rahmenflächen mit Fenster in der Mitte, `gritty_graf_bg_cutout`, `MagazineFront`, `MagazineChick`, `MagazineText`). Der Tunnel ist dabei aus (0x6fb038 = 0, ebenso im MAGAZINES-Bildschirm), die Bodenplatte `PLATFORM` wird übersprungen (0x4b1b70, Merker 0x735760).
- Auto: die Autoansicht der Garage mit der Autokonfiguration, die der Magazin-Satz beim Vergeben festhält (Konstruktor 0x513780: Satz +4, `FECarConfig__BuildRide`, `GarageMainScreen__SetRideInfo`).
- Kamera: Die elf Werte der Pose (Tabelle 5) sind ein fester Parametersatz von `SelectCarCameraMover` (Modus 5, 0x487b20 aus 0x4b07b8..0x4b0808): Wert 0 Gier, 1 Elevation, 2 Abstand, 3..5 Versatz, 6 Sichtwinkel, 7 Roll, 8..10 Ziel. Das entspricht P1, P0, P2, P8..P10, P4, P3 und P12..P14 in `scene/fe_scene.h`.
- Stand im Nachbau: Die Karriere hält beim Vergeben je Platz Coverwahl, Auto und Teile fest (Zeile `cover` im Spielstand; Spielstände von früher bekommen den Satz beim ersten Ansehen mit dem dann aktuellen Auto). Die Kamera kommt aus den elf Werten der Pose (`FeCameraParams::pose`: Gier, Höhe, Abstand, Versatz x/y/z, Bildwinkel, Rollen, Ziel x/y/z). Die Masken `gritty_graf_bg_cutout`, `side_gradients`, `cover_1`, `cover_2` tragen Objektbit 31 und werden hier eingeblendet, weil `FEng_SetVisible` (0x4f6970) nur Bit 0 kennt. Der Zufall für die Coverwahl hat einen eigenen Startwert statt des globalen Generators 0x6f227c.
- MAGAZINES-Hintergrund: `gritty_graf_bg` (deckend, z 200) liegt hinter dem Raster; der Bildschirm zeichnet keine 3D-Szene (Tunnel aus, 0x4e9662).
- Offen: `MAGAZINE_TEXTURES.BIN` (rund 7 MB) liegt ab Menüstart im Texturspeicher, das Original lädt sie erst beim Ansehen (0x51bad0).
- Offen: Ob Feld +0x450 (Bit 1 hebt am Titelauto die Teilstufe im Slot 0xc) sichtbar etwas ändert; beides ist nicht gebaut.
- Optikstufen (TASK_5..8, `visual_magazines`, 0x51b060): beim Betreten des Knotenpunkts aus den Teilen des Karriereautos. Stufe 1: Stoßstangen, Schweller, Spoiler, Haube, Felgen, Scheibentönung, Neon, Vinyl, Aufkleber. Stufe 2: dazu Dach, Auspuff, Lack. Stufe 3: dazu Scheinwerfer und Rückleuchten, die Haube darf durch einen Haubenaufkleber ersetzt sein. Stufe 4: Haube, Felgen, Spoiler, Vinyl Stufe 4, Stoßstangen und Schweller ab 3, der Rest genau 3. Breitbau Stufe 4 zählt als Stoßstangen und Schweller der Stufe 4.
- Streckenrekorde (TASK_9..12, `record_magazine_slot`): nach jedem Rennen auf Stufe schwer, in der Karriere wie im Schnellrennen (0x4aa0d9). Verglichen wird die beste Runde (Ergebniszeile +0x10 aus `racer+0x60`), bei offener Route also die Rennzeit, gegen die Rekorde der gefahrenen Strecke (Chunk 0x34201: Zeit in ms +0x80 vorwärts, +0x7c rückwärts). Drift: Punkte je Runde über Rekord/4 (s32 +0x88 vorwärts, +0x84 rückwärts, Strecke über 1300). Drag ist TASK_9, Rundkurs TASK_10, Drift TASK_11, Sprint TASK_12 (0x51b8d0, 0x51ba00, die Kurztexte nennen dieselbe Reihenfolge). Die Schwierigkeit in `[0x75f230]` ist als die des Rennens erschlossen. Am Original nicht im Spiel gegengeprüft.
- Cover: Chunk 0x30230 in `GLOBALB.BUN` (Lader 0x51c180, `assets/magazine_cover_data`) sind 8 Anzahlen und danach 8 Tabellen fester Satzlänge, jeder Satz mit 8 Byte Listenzeigern vorweg. Die Summe passt auf das Byte zur Chunkgröße. Unbenutzte Feldteile enthalten Reste des Quelltexts.
- Auswahl (`game/magazine_cover`, 0x51a8d0 mit 0x51c480): Zum Platz (Tabelle 7, Name +8) gehören die Varianten ab +0x10. Bei mehr als einer entscheidet eine erzwungene Position (1 bis Anzahl-1) oder der Spielzufall (Zustand 0x6f227c, `core/xorshift.h`: Zahl mod Anzahl). Danach zieht die Variante nacheinander je eine Zahl für Zeitungskopf, Schlagzeile, Modell, Hintergrund und Pose; die fünf Anzahlen stehen ab +0x10, die Indexlisten (16 Plätze) ab +0x28 im Abstand 0x40. Anzahl 0 zieht nichts und nimmt den ersten Eintrag. Index -1 beim Modell heißt kein Modellfoto, bei den anderen Listen der erste Satz (Satz 0 des Zeitungskopfs und des Hintergrunds trägt den Leerhash 0xcb898407). Das Ergebnis ist ein Objekt (Vtable 0x6c0130) mit Namen, den fünf Sätzen und dem Platz.
- **No DVD covers** (2026-12-27): the PC version has none, they came with Underground 2. `Speed.exe` 1.4 (US and EURO) contains the text "DVD" nowhere and names only the packages `MU_UG_MagazineGiveth`, `MU_UG_MagazineScreen` and `DummyMagazine*` for covers. `WinEvent` (0x5a0dc0) hands out reward kind 1 only and looks it up in the 27 magazine slots; the other kinds in the event table are part levels (0), cars (2), tracks (3) and kind 4 in events 1 and 10, which has the value 0 (its meaning is not known). The five labels with "DVD" in `Languages/Labels.bin` (`GCN_DVD_STATE_*`) are messages about the disc drive of the GameCube, "Disc Cover" there means its lid. Test: `career_no_dvd_covers`.

| Tabelle | Sätze x Byte | Inhalt |
|---|---|---|
| 0 | 26 x 0x0c | Magazinnamen (Hash) |
| 1 | 30 x 0x10 | Variante, Textur des Zeitungskopfs (`IT_MAST`) |
| 2 | 30 x 0xa8 | Schlagzeile (vermutet): x +0x94, y +0x98, Skalierung +0x9c/+0xa0, Farbe +0xa4 |
| 3 | 41 x 0x10 | Models: id, Textur (`HOT4_MODEL9`) |
| 4 | 54 x 0x14 | Hintergründe: Variante, Textur, Gruppe |
| 5 | 44 x 0x38 | Fahrzeugposen `Angle_n` (Kamerawerte als float): das Auto auf dem Cover wird in 3D gerendert |
| 6 | 30 x 0x168 | Varianten (`IMPORT_TUNER_1` ...) mit Indexlisten der möglichen Elemente |
| 7 | 27 x 0x50 | je Platz: Name +0x08, Anzahl +0x0c, Index in Tabelle 6 ab +0x10 |

Texturen: `FrontEnd/MAGAZINE_TEXTURES.BIN`. Zeitungskopf-, Hintergrund- und Modelltexturen sind alle 512x512; die Zusammensetzung zum Titelbild ist nicht belegt.
