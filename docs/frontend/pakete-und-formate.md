# Frontend: FEng-Pakete, Schriften, Sprachtexte

Paket "frontend" für Meilenstein 6. Das Modul zeigt das Hauptmenü `MU_Main_PC.fng` mit Originalgrafik, Originalschrift und Sprachtexten, spielt die Skripte der Pakete ab (Einblenden, Leuchtbalken, blinkende Pfeile), wählt mit den Pfeiltasten und führt über Quick Race und die Modusauswahl in die Streckenwahl. Bestätigen dort liefert ein `RaceRequest` (Modus, Strecke) nach außen.

Belegbilder (1024 x 768, aus `nfsu_test` mit `NFSU_FRONTEND_SHOT`), im Bilderordner (nicht im Repo):

| Bild | Inhalt |
|---|---|
| `20261130-frontend_main.png` | Hauptmenü nach 3 s, Fokus auf QUICK RACE |
| `20261130-frontend_main_statistics.png` | nach Pfeil runter: STATISTICS hervorgehoben |
| `20261130-frontend_mode.png` | Modusauswahl (CIRCUIT bis FREE RUN) mit Beschreibung |
| `20261130-frontend_track.png`, `..._track_next.png` | Streckenwahl Market Street, nach Pfeil rechts Stadium |

## Dateien

Alles unter `engine/frontend/`. Leser und Ablauf kennen kein D3D, nur `feng_renderer` und `front_end` zeichnen.

| Datei | Inhalt |
|---|---|
| `feng_hash.h` | `feng_hash` (FEng::HashName), Nachrichten- und Skript-Hashes |
| `feng_package.h/.cpp` | Leser für FEng-Pakete (Chunks 0x30203, 0x30210): Ressourcen, Objekte, Skripte, Nachrichtenantworten |
| `language.h/.cpp` | Sprachtexte (Chunk 0x39000) |
| `font.h/.cpp` | FEng-Schriften (Chunk 0x30201, FNTF) |
| `track_table.h/.cpp` | Streckentabelle (Chunk 0x34201), Modusmasken |
| `feng_player.h/.cpp` | Abspielen: Init-Skripte, Spuren, Skriptereignisse, Antworten, Knopfauswahl, Weltlage |
| `feng_renderer.h/.cpp` | Zeichnen als 2D-Vierecke mit D3D9 (Bilder, CBV-Bilder, Text) |
| `front_end_flow.h/.cpp` | Menüablauf ohne Grafik: Hauptmenü, Modusauswahl, Streckenwahl, `RaceRequest`; reicht die Karrierebildschirme weiter |
| `quick_race_flow.cpp` | Streckenwahl und Rennoptionen des Schnellrennens ([quick-race.md](quick-race.md)) |
| `screen.h` | Liste der Bildschirme |
| `career_screens.h/.cpp` | Karriere: Knotenpunkt, Karte, Briefing mit Auftraggeber und Sperrmeldungen (`race/karriere.md`) |
| `career_map.h/.cpp` | RACE MAP: Streckenkarte und Symbolreihe (`frontend/karriere-bildschirme.md`) |
| `career_shop.h/.cpp`, `tuning_rows.h` | Leistungsteile der Karriere auf `MU_PerformanceStats.fng` |
| `garage_screens.h/.cpp` | Garage: optisches Tuning (`module-garage.md`) |
| `profile_screens.h/.cpp`, `text_entry.h` | USER PROFILE mit Namenseingabe (`frontend/spielerprofile.md`), Liste und Spielstände in `engine/game/profiles` |
| `post_race_screens.h/.cpp` | `PostRaceResults.fng` und `PostRaceMenu.fng` aus `INGAMEB.BUN` |
| `race_results.h/.cpp` | Ergebniszeilen aus dem Rennen und Ablauf der Seiten nach dem Ziel |
| `pause_menu.h/.cpp` | Pausemenü mit OPTIONS im Rennen (`frontend/optionen-und-pause.md`) |
| `options_screens.h/.cpp` | OPTIONS aus Hauptmenü und Pausemenü |
| `options_controls.cpp` | Controller Setup: the key bindings of `OptionsScreens` |
| `hud_setup_screen.h/.cpp` | Setup Player HUD |
| `menu_input.h` | Menütasten mit Flankenerkennung, die Aufnahme für die Tastenbelegung und im Hauptmenü die Namenseingabe |
| `feng_text.h` | Helfer für Texte im Code. Wichtig: `$$` ist das Dollarzeichen, ein einzelnes `$` beendet den Text |
| `front_end.h/.cpp` | fertiges Modul: lädt Texturen/Schriften, Tasten mit Flankenerkennung, zeichnet |

Tests: `tests/test_frontend.cpp` (Leser gegen FrontB.lzc, English.bin, GLOBALA/B, alle 184 Pakete aus FrontB.lzc, GLOBALB.BUN, InGameB.lzc lesen und 5 s abspielen), `tests/test_frontend_flow.cpp` (Skriptwerte, Navigation, ganzer Ablauf bis `RaceRequest`; mit `NFSU_FRONTEND_SHOT=<ordner>` zusätzlich Fenster und Bilder).

## Belegte Formatfakten

Quellen: Caliko06-Klon (Commit 78f6fc3), Dekompilat `census/ghidra/decomp_0x4a6800_0x54c000.c` (Adressen = Speed.exe 1.4), Spieldaten. Konstanten aus Speed.exe gelesen im Abbild der eigenen Installation (Datei-Offset = Adresse - 0x400000).

### Pakete (Chunks 0x30203 und 0x30210)

- 0x30210: u32 Paket-Hash, dann JDLZ-Strom der `.fng` (FrontB.lzc: 147 Pakete, alle JDLZ). MU_Main_PC.fng hat den Hash 0x5b543f80 wie in `frontend_menu.md`. 0x30203: meist die rohe `.fng`, in GLOBALB.BUN stecken in drei 0x30203-Chunks stattdessen 0x30210-Chunks (Daten).
- `.fng`: u32 0xe76e4546, u32 Größe, Unterchunks {u32 Kennung, u32 Größe}. `PkHd`: Version >= 0x20000 an Dateioffset 0x10 (FUN_00500eb0 0x500eb0), Name ab PkHd +0x18. `TypS`: Typ -> Datengröße (Image 0x54, Group 0x44, String 0x44, CBV Image 0x94). `TLs`+0xf4 nennt die Felder je Typ mit Namen und Vorgabe (Color, Pivot, Position, Rotation, Size, Upper Left, Lower Right, vier Eckfarben).
- `Res`+0xcc: `RsNm` Namen, `RsRq` u32 Anzahl + je 6 Dwords {Hash, Namensoffset, Art, 0, 0, 0} (FUN_005011e0 0x5011e0). Art 1 = Textur, 2 = Schrift. Der Hash ist `feng_hash` des vollen Pfads (`\SPEED\WORLD\...\WHITE16X16.BMP` -> 0x4658b4b0, geprüft). Die Textur im TPK heißt wie der Dateiname ohne Endung, groß (`WHITE16X16`, `NFSU_LOGO`).
- `Obj`+0xcc: `Butn` (Anzahl Knöpfe), je Objekt `FOb`+0xea mit `ObjD`, `Scrp`, `MsgR` (FEPackage::LoadObjects 0x5013a0). Felder darin {u16 Kennung, u16 Länge}.
- `ObjD` (FUN_005017d0 0x5017d0): `Ot` Typ, `On` Name, `OP` {guid, Hash, Flags, s16 Ressource}, `PA` guid des Elternobjekts, `SA` Datenblock (Länge/4 Dwords nach obj+0x2c), `If` Bildflags. String-Felder (FUN_00501ac0): `St` UTF-16, `SH` Sprachtext-Hash, `Sj` Ausrichtung, `Sl` Zeilenabstand, `Sw` Breite, `Sb` Puffer, `SL` Labelname.
- Flags: Bit 0 unsichtbar (FEObject::SetInvisible setzt 0x400001, SetVisible löscht Bit 0, Dekompilat Zeile 59094 ff.), Bit 28 Knopf (kommt in die Knopfliste +0x84, Fall `OP`).
- Datenblock: Color 4 x int, Pivot, Position, Rotation (Quaternion), Size, UV, Eckfarben. Position und Size: FEObject::GetTopLeft 0x4f6d10 rechnet oben links = Position - Size * 0.5 (0.5 = Speed.exe 0x6cc7dc, im Abbild gelesen). Bilder sind also um die Position zentriert.
- Skripte (FEObject::LoadScripts 0x501ea0): `Sn` Name, `Sh` {Hash, Länge ms, Flags, Spuranzahl}, je Spur `FI` (Byte 0 Art, 1 Größe, 2 Interpolation, 3 Aktion, 24 Bit Länge), `To` Dword-Offset, `Kd` Schlüssel je {u32 Zeit, Wert}: der erste ist der Grundwert, die übrigen Abweichungen davon. Beispiel QuickRace Init: Alpha 455, Abweichung -455 bei 0 ms und 1320 ms, -200 bei 1400 ms: der Text erscheint nach 1,32 s und ist bei 1,4 s mit 255 voll da. `EV` je 12 Byte {Nachricht, Ziel-guid, Zeit}.
- Spurarten (`FI` Byte 0, FUN_004fc100): 3 zwei floats, 4 drei floats, 5 Quaternion (Rotation), 6 vier int (Farbe). Bei Farbe und floats wird die Abweichung addiert. Bei Art 5 ist sie eine Drehung: zwischen zwei Schlüsseln Kugelinterpolation auf dem kurzen Weg (ab Skalarprodukt 0,999 = 0x6cc96c linear mit Normieren, FUN_004fc640), dann Multiplikation mit dem Grundwert (FEQuaternion_Multiply 0x4fbfc0). Addiert man auch hier, entstehen keine Einheitsquaternionen und drehende Objekte pumpen (die Ringe in `MU_Main_PC.fng`).
- Init-Skript: Hash 0x1744b3, FEPackage::LoadObjects sucht genau diesen Wert.
- Nachrichten (gameflow.md Abschnitt 4): 0x0c407210 Accept, 0x911ab364 Back, 0xabc08912 Highlight, 0x55d1e635 Unhighlight. cFEng::SetCurrentButton 0x4f5ed0 schickt Unhighlight an den alten und Highlight an den neuen Knopf. `MsgR`: `Mi` Nachricht, je Antwort `Ri` Art, `Ru` Wert, `Rt` Ziel. Arten (Schleife 0x4f1040): 0 startet Skript `Ru`, 1 schickt Nachricht `Ru` an Objekt `Rt`, 2 reicht sie an den Bildschirmcode, 0x300 und 0x301 sind Bedingungen (weiter nur, wenn Skript `Ru` läuft bzw. nicht läuft), 0x500 ist sonst, 0x501 Ende (0x4fe500).
- Script events (`EV`: message, target, time) with target 0 go to every object of the package that has a handler (message loop 0x4f0b00). The original queues them and delivers them after all objects have moved on (0x4ef2a3), `PackagePlayer::deliver_broadcasts` does the same once per update. Pages such as `PC_LoadSave.fng`, `PC_keyboard_config.fng` and `MU_OnlineGameModeSelect.fng` fade in this way: script `CALL` of one object sends a message per part, the part answers with `APPEAR`. The special targets -1 to -6 are not built. That the chosen row waits for its `APPEAR` before it lights up is our own rule. In `PC_LoadSave.fng` the original does it with the package's own response to 0x53f9cf (next point): it chooses `Save_01` at 1400 ms, together with the message that fades the rows in.
- `PkgR` holds responses of the package itself, built like `MsgR` (handler list at package +0x50, looked up at 0x4f0bda and 0x4f0d30). The engine does not read it. Its response to Back (0x911ab364) passes the message to the screen code. Kind 0x100 makes an object the current button (0x500350).
- **Pages do not fade out on the PC.** `PC_LoadSave.fng` and `MU_OnlineGameModeSelect.fng` have a script `BACK` (160 ms, its messages start `FADEOUT` on the parts), and their `PkgR` starts it on Back with message 0xcb1aa27f. The same response also tells the screen code about Back, and that asks for the next package at once (0x4173c7 for the save games, 0x54eefb for the online modes, both through 0x4f6360, which queues the change at 0x4f0800). The change is carried out in the same update, right after the messages (0x4ef2a3, then 0x4ef2aa: 0x4f1430 removes the old package with 0x4eebf0 and loads the new one with 0x4eede0). So `BACK` starts, but no picture of it is ever drawn, and the engine changes the page at once too. `MU_OnlineGameRoom.fng` and `MU_OnlineMenu.fng` have the script, but nothing in the package sends 0xcb1aa27f, nor does Speed.exe contain the number. `PC_keyboard_config.fng` and `PC_joypad_config.fng` have no such script. Read in the program and the packages, not measured in the running original.
- Reihenfolge beim Öffnen: Die Knöpfe weisen Highlight mit 0x301 Init ab, solange ihr Init-Skript sie einblendet. Am Ende meldet das Paket 0x35f8620b, dann startet der Bildschirmcode Highlight am gewählten Knopf (Hauptmenü 0x4b3304). Der gewählte Eintrag erscheint also mit allen anderen und leuchtet erst danach auf, so auch in Aufnahmen der PC-Fassung. `PackagePlayer` startet Highlight, wenn Init des gewählten Knopfs endet.
- Zwölf Texte der Konsolenfassungen (Help, Accept, Back, SELECT und andere) stehen noch in den Paketen, der PC zeichnet sie nie (Vergleich der Label-Hashes ab 0x4f274a).
- Leuchtbalken kommen aus den Daten: das HighLight-Skript von QuickRace hat ein `EV` 0xabc08912 an guid 0xd30ee (`hightlight02`), dessen `MsgR` startet dort HighLight. Nichts davon ist im Code fest verdrahtet.
- Tiefe: FUN_004f5d80 sortiert nach transformiertem z (Pivot + Position), Radixsort FUN_004f16d0 aufsteigend, stabil. Objekte mit Alpha 0 werden übergangen.

### Schriften (Chunk 0x30201)

- FEngFont_Init 0x4f44c0: Schriftname bei +0, Texturname bei +0x100, FNTF-Block bei +0x200. Schlüssel `feng_hash(Name)`, Textur `feng_hash(Texturname)`. Zeilenhöhe = FNTF Byte +0x12 + Byte +0x13 (Knoten +0x24).
- Glyphentabelle: Anzahl FNTF +0xa, Offset +0x14, Eintrag 16 Byte bei Flag 0x40000 (FUN_004f4d00). Felder laut FUN_004f4790: +0 Zeichen, +2 Breite, +3 Höhe, +4 u, +6 v, +9 s8 x, +0xa s8 y, +0xe s16 Vorschub. Viereck mindestens 4 breit (0x6cc908 = 4.0), UV mit einem Texel Rand.
- Ersatztabelle Speed.exe 0x6f9490: 0x9583aa1a (FONT_CONDUITMDITCTT38BI) -> 0x5b9d88b9 (CONDUITMDITC_TT21I), gelesen im Abbild, ausgewertet in FUN_004f43d0.
- Fundorte: Languages/English.bin hat sechs Schriften (u. a. conduitmditc_tt14i, 202 Zeichen, Zeilenhöhe 20), `conduitmditc_tt21i` (Zeilenhöhe 27) steht in Global/GLOBALA.BUN. Texturen: CONDUITMDITC_TT14I in LanguageTextures.bin, CONDUITMDITC_TT21I in GLOBALA.BUN.
- Ausrichtung (FUN_004f48b0, FUN_004f5000, FUN_004f5030; -0.5 = 0x6cc920): Bit 0 waagrecht mittig, Bit 1 rechts, Bit 2 senkrecht mittig, Bit 3 unten. `^` und `\n` brechen um, `$$` ist ein `$`, ein einzelnes `$` ohne vorheriges `$$` beendet den Text.

### Sprachtexte (Chunk 0x39000)

Format nach Caliko06 `tools/re/lang.py`: Zeichentabelle, Anzahl, Tabelle {Hash, Offset} sortiert, Texte. English.bin: 3846 Texte, `MU_MAIN_UNDERGROUND` 0xc6fd2991 = "GO UNDERGROUND" (Test).

### Modusauswahl und Strecken

- SetupModeButtons 0x4b70c0: blendet Mode_1..Mode_7 aus und vergibt sie der Reihe nach (AddModeButton 0x4b6fe0 setzt den Sprachtext): CIRCUIT 0xd14b7fcd, SPRINT 0x817e429a, DRAG 0x8d9a96d8, DRIFT 0x40ed9413, LAP KNOCKOUT 0x7019fb10, FREE RUN 0xcc4e72b1, je mit Beschreibungstext für `Description`.
- Streckentabelle 0x34201 in GLOBALB.BUN: 31 Zeilen zu 0xfc Byte, +0x6c Nummer, +0x74 Modusmaske. FUN_004ab470: Modus 0 -> Bit 1, 1 -> 4, 2 -> 0x40, 3 -> 0x10, 4 -> 0x20, 5 -> 2, 6 -> 8. Daten: Rundkurse 0x71, Sprints 0x24, Drag 2, Drift 8, Teststrecke 1099 0.
- Streckenname: Sprachtext `TRACK_NAME_<id>` (1001 = "Market Street"). Vorschaubilder `TRACK_<id>_ICON` (128 x 64) in FrontB.lzc.
- Registry 0x6f94d8 (gelesen im Abbild): MU_QuickRaceTrackSelect.fng hat Merker 1, daher liegt MU_HorizontalBrowserBack.fng darunter (gameflow.md Abschnitt 4).

## Annahmen (nicht belegt, am Bild geprüft)

- Farbreihenfolge im Datenblock B, G, R, A und einfaches MODULATE mit voller Vertexfarbe. Gegenprobe am Bild: Caliko06 `docs/media/garage.png` (Originalcode im Browser) zeigt dieselbe obere Leiste aus MU_HorizontalBrowserBack.fng mit etwa RGB (14, 52, 74) bei (600, 20); unsere Streckenwahl hat dort (11, 50, 71). Mit MODULATE2X (weil WHITE16X16 Texel 0x80808080 hat) käme (0, 126, 190), mit R, G, B statt B, G, R orange. Offen bleibt, warum FUN_004f48b0 das erste Dword ins Rot-Byte legt und die Farbe halbiert; der PC-Renderer (0x514530) ist nicht gelesen.
- Ursprung des 640 x 480-Schirms in der Mitte, y nach unten, ohne Perspektive. Die Blickmatrix (cFEng::GetViewTransformation 0x4f5660) fehlt im Dekompilat.
- Zeichenreihenfolge: größte Tiefe zuerst, bei Gleichstand das spätere Objekt zuerst. Mit der umgekehrten Richtung läge der Hintergrund MenuScreen (z 119) über allem.
- Gruppenfarbe und Gruppen-Size wirken auf die Kinder (sonst wären alle sechs Leuchtbalken sichtbar).
- `Sh`-Flag Bit 0 = Schleife ("pulse" blinkt).
- Bit 31 der Objektflags blendet auf dem PC nichts aus. `RenderObject` (0x4f5640) prüft nur Bit 0 (unsichtbar). Der Zeichendurchlauf 0x4f04e0 überspringt Bit 31 nur, wenn Byte 0 der FEngine null ist, und der Konstruktor von cFEng setzt es auf 1 (0x4f52a3). Was wie ein vom Code eingeblendetes Objekt aussieht, blendet der Spielcode selbst aus: `ControllerMessageBG` in der Streckenwahl per `FEng_SetInvisible` (0x4b7ffa).
- Knöpfe ohne `MsgR` (Mode_N) bekommen beim Fokuswechsel direkt ihr Skript "Highlight"/"Unhighlight" (Namen FEObject::FireHighlight 0x4f8dd0, nicht gelesen).
- Navigation: nächster sichtbarer Knopf in Pfeilrichtung, am Ende umlaufend. Das Original sucht in FUN_004fa140 (nicht gelesen). Startfokus QuickRace wie in Caliko06 beobachtet.

## Kerning (NFS-6431)

0x6387f0: a glyph record has the number of its pairs at +0x0b and the first one at +0x0c, the table of the font (FNTF +0x18) holds the previous character and a signed amount. Drawing (0x4f48b0, call at 0x4f4bed) adds the amount before the glyph. Measuring (0x4f4d00, call at 0x4f4e09) passes an address instead of the character and never finds a pair, so centring and line breaks use widths without kerning; `Font::line_width` keeps that. Only `font_arial`, `font_arial12`, `font_impact36` and `font_conduitmditctt38bi` have pairs. Not copied: after a wrapped line the original takes the space as the previous character, and while wrapping it compares the kerned position with the width. Test: `frontend_font_kerning`.

When the main menu selection changes, `FrontEndFlow::show_main_description` sets the selected entry's description and runs its `FadeIn` script (Speed.exe 1.4, 0x4b31b0).

## Offen

- `MsgR` response types 3 and 0x100 to 0x2c2, `Targ` broadcast recipients, `PkgR` and broadcasts to 0xfffffffb are unimplemented.
- Hauptmenü: PLAY ONLINE steht in [module-net.md](../module-net.md#the-menu). GO UNDERGROUND steht in `race/karriere.md`, CUSTOMIZE RIDE in `module-garage.md`.
- Escape ist im Menü wie Rücktaste "Zurück" (im Original liegt die Menüaktion Back, Tabelle 0x7032d8, auf beiden; Caliko06 `tools/blog_dev.py`). Im Hauptmenü fragt Zurück nach dem Abmelden (0x4b35d1), ohne Profil "QUIT TO WINDOWS ?"; beides mit vorgewähltem Cancel. `MenuMode` schaltet dafür das Schließen des Fensters durch Escape ab. In den Betrachter-Modi schließt Escape weiter das Fenster. Closing the window: [optionen-und-pause.md](optionen-und-pause.md).
- Die Maus steht in [mouse.md](mouse.md).
- Objekttypen außer 1, 2, 5, 9 (Film, Modell, Multi-Image) werden nicht gezeichnet; Objekte mit Flag 0x100000 (Bibliotheksverweis, FUN_00502840) werden wie normale gelesen.
