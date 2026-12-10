# Modul frontend: Hauptmenü aus den FEng-Paketen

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
| `screen.h` | Liste der Bildschirme |
| `career_screens.h/.cpp` | Karriere: Knotenpunkt, Karte, Briefing mit Auftraggeber und Sperrmeldungen (`docs/module-race.md`, Abschnitt Karriere) |
| `career_map.h/.cpp` | RACE MAP: Streckenkarte und Symbolreihe (Abschnitt "RACE MAP") |
| `career_shop.h/.cpp`, `tuning_rows.h` | Leistungsteile der Karriere auf `MU_PerformanceStats.fng` |
| `garage_screens.h/.cpp` | Garage: optisches Tuning (`module-garage.md`) |
| `profile_screens.h/.cpp`, `text_entry.h` | USER PROFILE mit Namenseingabe (Abschnitt "Spielerprofile"), Liste und Spielstände in `engine/game/profiles` |
| `post_race_screens.h/.cpp` | `PostRaceResults.fng` und `PostRaceMenu.fng` aus `INGAMEB.BUN` |
| `race_results.h/.cpp` | Ergebniszeilen aus dem Rennen und Ablauf der Seiten nach dem Ziel |
| `pause_menu.h/.cpp` | Pausemenü mit OPTIONS im Rennen (Abschnitt "Pausemenü") |
| `options_screens.h/.cpp` | OPTIONS aus Hauptmenü und Pausemenü |
| `menu_input.h` | Menütasten mit Flankenerkennung, die Aufnahme für die Tastenbelegung und im Hauptmenü die Namenseingabe |
| `feng_text.h` | Helfer für Texte im Code. Wichtig: `$$` ist das Dollarzeichen, ein einzelnes `$` beendet den Text |
| `front_end.h/.cpp` | fertiges Modul: lädt Texturen/Schriften, Tasten mit Flankenerkennung, zeichnet |

Tests: `tests/test_frontend.cpp` (Leser gegen FrontB.lzc, English.bin, GLOBALA/B, alle 184 Pakete aus FrontB.lzc, GLOBALB.BUN, InGameB.lzc lesen und 5 s abspielen), `tests/test_frontend_flow.cpp` (Skriptwerte, Navigation, ganzer Ablauf bis `RaceRequest`; mit `NFSU_FRONTEND_SHOT=<ordner>` zusätzlich Fenster und Bilder).

## API

```cpp
namespace nfsu::frontend {
struct RaceRequest { RaceMode mode; int track_id; bool reverse; };
enum class MenuKey { Up, Down, Left, Right, Accept, Back, Customize, Delete, Quit };

class FrontEnd {
public:
    FrontEnd(IDirect3DDevice9* device, const std::string& data_dir, const std::string& language = "English");
    void handle_input(Window& window);         // Pfeile, Enter, Rücktaste (Flanken), bei der Namenseingabe Zeichen
    void press(MenuKey key);
    void update(float dt_seconds);
    void draw(int width, int height);          // zwischen Device::begin_frame und end_frame
    std::optional<RaceRequest> take_race_request();
    const FrontEndFlow& flow() const;
};
}
```

`RaceMode` hat die Werte des Spiels (0 Circuit, 1 Sprint, 2 Lap KO, 3 Free Run, 4 Multiplayer, 5 Drag, 6 Drift). Unterhalb von `FrontEnd` sind `FrontEndFlow` (testbar ohne Fenster), `PackagePlayer` und `FengRenderer` einzeln nutzbar, z. B. für andere FEng-Bildschirme (Ladebildschirm, HUD-Pakete aus InGameB.lzc).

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
- Nachrichten (gameflow.md Abschnitt 4): 0x0c407210 Accept, 0x911ab364 Back, 0xabc08912 Highlight, 0x55d1e635 Unhighlight. cFEng::SetCurrentButton 0x4f5ed0 schickt Unhighlight an den alten und Highlight an den neuen Knopf. `MsgR`: `Mi` Nachricht, je Antwort `Ri` Art, `Ru` Wert, `Rt` Ziel. In den Daten: Art 0 startet Skript `Ru`, Art 2 reicht Nachricht `Ru` an den Bildschirmcode.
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
- Bit 31 der Objektflags = vom Code eingeblendet (ControllerMessageBG wäre sonst ein schwarzer Vollbild-Kasten).
- Knöpfe ohne `MsgR` (Mode_N) bekommen beim Fokuswechsel direkt ihr Skript "Highlight"/"Unhighlight" (Namen FEObject::FireHighlight 0x4f8dd0, nicht gelesen).
- Navigation: nächster sichtbarer Knopf in Pfeilrichtung, am Ende umlaufend. Das Original sucht in FUN_004fa140 (nicht gelesen). Startfokus QuickRace wie in Caliko06 beobachtet.
- Alle Quick-Race-Modi gelten als freigeschaltet.

## Offen

- Antwortarten 1, 0x301 und 0x501 in `MsgR`, `Targ` (Empfänger von Rundsendungen) und `PkgR` werden nicht ausgewertet. Rundsendungen (Ziel 0xfffffffb) fehlen, deshalb bleibt die Beschreibung im Hauptmenü leer (das Spiel setzt sie im Code, 0x4b31b0).
- Kerning (FUN_006387f0) fehlt, Zeichen stehen nur nach Vorschub.
- Streckenwahl: Mitte bleibt schwarz (im Spiel Streckenkarte/3D-Szene, MU_TrackMapScroller.fng, TSELECT.BIN), keine Länge und Bestzeit, kein Rückwärts, keine Mehrstreckenliste. Autowahl (MU_QuickRaceCarSelect) und Rennoptionen werden übersprungen.
- Hauptmenü: STATISTICS meldet "disabled", PLAY ONLINE "Server down" (Abschnitt Optionen und Hauptmenü). GO UNDERGROUND steht in `module-race.md`, CUSTOMIZE RIDE in `module-garage.md`.
- Escape schließt das Fenster (`Window::handle_message`), daher ist "Zurück" die Rücktaste.
- Maus, DirectInput, Ton (`NotifySoundMessage`) fehlen.
- Objekttypen außer 1, 2, 5, 9 (Film, Modell, Multi-Image) werden nicht gezeichnet; Objekte mit Flag 0x100000 (Bibliotheksverweis, FUN_00502840) werden wie normale gelesen.

## Integrationsnotiz für app/main.cpp

`app/main.cpp` ist nicht geändert. Vorschlag: neuer Modus `-mode menu` (Vorgabe für das fertige Spiel), das Menü läuft, bis es ein `RaceRequest` liefert, dann wird wie bisher der Streckenmodus mit `r->track_id` aufgebaut.

```cpp
#include "frontend/front_end.h"

// in run(), nach TextureCache textures(d3d):
std::unique_ptr<frontend::FrontEnd> menu;
if (opt.mode == "menu") menu = std::make_unique<frontend::FrontEnd>(d3d, opt.data_dir);

// in der Hauptschleife, vor begin_frame:
if (menu) {
    menu->handle_input(window);
    menu->update(dt);
    if (auto r = menu->take_race_request()) {
        log_line("Rennen: Modus %d, Strecke %d", int(r->mode), r->track_id);
        menu.reset();
        // opt ist const: den Streckenaufbau aus dem Zweig opt.mode == "track" in eine Funktion ziehen,
        // z. B. load_track(d3d, textures, opt.data_dir, std::to_string(r->track_id), city, camera, car_world)
    }
}

// nach begin_frame:
if (menu) {
    menu->draw(device.width(), device.height());
    device.end_frame();
    continue;  // Screenshot-Logik (-shot) vorher wie bisher behandeln
}
```

Hinweise für den Einbau:

- `draw` setzt eigene Zustände (Z aus, Culling aus, Alpha-Blending, Clamp) und stellt Z, Culling CCW, Blending aus und Wrap danach zurück. Die 3D-Szene ruft ohnehin `setup_fixed_function` je Bild.
- Texturen liegen in D3DPOOL_MANAGED (eigener `TextureCache` im Modul) und überstehen ein Reset.
- Geladen werden FrontB.lzc (4 MB JDLZ, einmal für Pakete und einmal für Texturen), GLOBALA.BUN, GLOBALB.BUN (zweimal: Texturen und Streckentabelle), LanguageTextures.bin und die Sprachdatei. Ladezeit nicht gemessen.
- Für "Zurück" mit Escape müsste `Window` Escape nicht mehr selbst in WM_CLOSE übersetzen (Modul platform, nicht Teil dieses Pakets).
- Einen Lauf mit Bildern liefert: `$env:NFSU_FRONTEND_SHOT="<ordner>"; .local/bin/nfsu_test.exe <spieldaten> frontend_screenshots`.

## Autowahl und Tuning (02.12.2026)

Nach der Streckenwahl folgen zwei eigene Bildschirme auf Originalpaketen aus FrontB.lzc (`FrontEndFlow::Screen::CarSelect`,
`Screen::Tuning`):

- Autowahl: `MU_QuickRaceCarSelect.fng` über `GarageMain.fng` (Name in `PlayerName_P1`), das Auto zeichnet `MenuMode` in 3D
  mit der Frontend-Lichttabelle davor. Links/rechts wechselt unter allen Tunern (CarTypeInfo +0xc54 == 0) mit Ordner unter
  `Cars/`, Anzeige Hersteller (+0xc0) und Name. Enter startet, C (im Spiel JOY_EVENT_FENG_BUTTON1, "Customize Car") öffnet
  das Tuning, Rücktaste zurück zur Streckenwahl. Ausgeblendet: Vorschaureihe `car_thumb`, `SecondaryCarLogo`, Schloss, Demo-Hinweis.
- Tuning: `MU_PerformanceStats.fng`, Zeilen `Upgrade_1..9` = Motor, Getriebe, Reifen, ECU, Turbo, Bremsen, Gewicht, Fahrwerk,
  Nitro (Pfade 2, 6, 7, 5, 3, 8, 0, 1, 4 in `UpgradeSpec`). Hoch/runter wählt die Zeile ("> "), links/rechts die Stufe 0..3;
  sichtbar bleibt nur das Feld `Upgrade_<Stufe>_<Zeile>` der eingebauten Stufe (0 = S, 4 = U für Junkman, nicht wählbar).
- Das Spiel baut diese Listen im Code (GarageMainScreen 0x4af620, ChooseGaragePerfPath 0x509dd0, GaragePerfTuner 0x50a5d0,
  Caliko06 `docs/re/garage.md`); Preise, Freischaltungen, Wertebalken und Logos sind nicht nachgebaut.

## RACE MAP (06.12.2026)

`MU_UG_MapScreen.fng` liegt über `MU_TrackMapScroller.fng`. Beide Pakete enthalten nur Platzhalter, den Inhalt setzt der Spielcode. Ohne ihn stand ein gelber Verlauf über dem Bild (die gelb getönten Linienobjekte `TrackEffect`/`SprintEffect` ohne Textur) und oben Sternchen (`GenericPlaceholder.tga`). Gelesen an der Disassembly des eigenen Abbilds und am Dekompilat des Caliko06-Klons (Commit `78f6fc3`, `census/ghidra/decomp_0x4a6800_0x54c000.c`).

- **Kartentexturen** liegen in `Global/DYNTEX.BIN`. Geladen werden nur die Namen mit `TRACK_`, `SPRINT_TRACKS_BACK` und `DRIFT_TRACKS_BACK`.
- **Welches Bild** (0x4b92a0): Strecke unter 1100 und 1200 bis 1299 `TRACK_<id>`; Sprints 1101, 1102, 1106 bis 1109 `SPRINT_TRACKS_BACK2`, die übrigen 11xx `SPRINT_TRACKS_BACK`; Drift 1300 bis 1304 `DRIFT_TRACKS_BACK`, ab 1305 `DRIFT_TRACKS_BACK2`. Die Linie ist immer `TRACK_<id>_SPLINE` (0x4bbd3d).
- **Welche Objekte** (0x4bb5d0, 0x4bba40, 0x4bb8f0, 0x4bb980): anfangs sind alle vier aus; Strecken mit Modusmaske Bit 2 (Sprint) zeigen `SprintImage` und `SprintEffect`, alle anderen `TrackImage` und `TrackEffect`; die Linie spielt "Pulse". Strecke ist die erste Etappe des gewählten Events (Event +0x78).
- **Symbolreihe** (Liste 0x4c4a60, FEListBox 0x4f8370 bis 0x4f8b80): `master_thumb` und alle `thumb` sind aus, je offenem Event trägt ein `thumb` das Bild `MODE_ICON_<Art>` bzw. `..._TOURNAMENT` (0x4c4920). Das gewählte steht an der Stelle von `master_thumb`, die Nachbarn eine Breite (128) daneben. Größe 1 - |x| / 320, Unterkante fest, Alpha mal Größe hoch drei, sichtbar nur bis |x| = 200.
- **Runden** nur bei Rundkurs, Drift und Knockout (0x4c4c60).
- "Incoming Message" und "Accept Message" unten wechseln aus den Paketskripten, das ist so vorgesehen (Handler 0x4c4f50 startet dieselben Skripte).
- **Noch nicht:** weiches Rollen der Reihe und das Pulsieren des gewählten Symbols (0x4f89d0), Cash und Eintrittsgeld (Objekte fehlen im PC-Paket), die Streckenwahl im Quick Race nutzt die Karte noch nicht.
- **Tests:** `frontend_race_map`.

## Hintergrundszene (05.12.2026)

Im Hauptmenü und in der Autowahl fährt das Auto durch einen Tunnel (`engine/scene/fe_scene.*`, eingebunden in `app/menu_mode.cpp`). Gelesen am Dekompilat des Caliko06-Klons (Commit `78f6fc3`) und an den Daten; drei Namen des Klons passen nicht zur Aufgabe der Funktion: `DrawEmitters` zeichnet die Straßensegmente, `Emitters_DrawFlares` deren Flares, `CarOverlays_QueueByView` den Himmel.

- **Daten:** Solids `TRFE_ROAD02_A` und `TRFE_ROAD02_02_A` bis `_09_A` (ein Segment, 100 m lang, gemessen), `SKYDOME` aus `FrontEnd/FrontB.lzc`; Texturen und Texturrecords (Alphatest, Mischen) aus `FrontEnd/Road_Segment.bin`. Die Suffixe sind eigene Modelle je Durchgang: `_A` Hauptansicht, `_Z` nasse Straße (gespiegelt), `_Y` Umgebungskarte des Autos (Init 0x4ada60, belegt).
- **Texturen außerhalb von Road_Segment.bin (06.12.2026):** Das Spiel sucht in allen geladenen Paketen (Solid_ResolveTextures 0x53f9b0, Texture_FindByHash 0x5461c0). `HEADLIGHTGLOW`, der Lichtschein an den Pfeilern in `TRFE_ROAD02_03_A`, liegt in `Global/GLOBALB.BUN` (Mischart 2, additiv). Ein Hash (0xc2456b43, sechs Dreiecke) steht in keinem Paket: dafür nimmt das Spiel `DEFAULTALPHA` (0x735514), eine vollständig durchsichtige Textur. Vorher zeichnete die Engine beide mit ihrer weißen Ersatztextur deckend, das waren die beigen Vierecke an der Decke.
- **Straße:** fünf Segmente bei x = 200 - (Weg mod 100) - k * 100, z = 0,291, Schleife 200 m; das Auto steht bei x = 0 mit der Front nach +x (0x4ae530, 0x4ae650, belegt).
- **Tempo:** Ziel 50 km/h im Hauptmenü, 20 in Garage und Autowahl, 1 in Felgen- und Lackwahl; Annäherung 10 km/h je Sekunde; Pendeln ±(2 sin(0,125 t + 51) + 3 sin(0,2 t + 117)) km/h, ab 20 km/h voll, unter 5 km/h aus (0x4ae222..0x4ae381, belegt).
- **Kamera** (`SelectCarCameraMover` 0x486c80, Update 0x4870c0, Matrixkette 0x487680): Parametersatz Elevation, Gier, Abstand, Roll, Sichtwinkel (horizontal), Versatz, Ziel. Hauptmenü fest auf Preset 0 (87,239°, 223,068°, 3,19, Roll 6,626°, 68,466°), Autowahl auf dem Standard-Orbit (93°, 115°, 6, 45°, Ziel (0, 0, 0,75)). Übergang kosinusförmig, Dauer (|dElevation| + |dGier| + 2 |dSichtwinkel|) * 0,0055 s, mindestens 0,3 s (belegt). Augenposition eye = Rz(-Gier) * Rx(-Elevation) * (-Versatz - (0, 0, Abstand)): Deutung vermutet; die Blickrichtung der Autowahl (schräg von hinten links) passt zum Vergleichsbild `docs/media/garage.png` im Klon.
- **Auto:** im Hauptmenü der SKYLINE (Original: FE_SKYLINE mit DUMMY_SKIN1/DUMMY_WHEEL1), in der Autowahl das gewählte Auto; z = Bodenabstand + 0,02, Räder drehen mit dem Straßenweg (Radius hier fest 0,32 m).
- **Kein Nebel** im Frontend (die Werte werden berechnet, aber nie gelesen).
- **Schmuck neben dem Logo:** die Ringe (`circle.tga`), die blinkenden Balken und die Pfeile (`arrow3.tga`) im Hauptmenü gehören zum Paket und laufen dort als Schleifenskripte. Im Abbild verweist kein Code auf ihre Objekthashes, sie bleiben also sichtbar.
- **Tests:** `fe_scene_camera_and_motion` (Augenpositionen, Übergangsdauer, Annäherung, Pendeln), `fe_scene_render` (offscreen: Tunnel und Straße im Bild, Straße bewegt sich).
- **Noch nicht:** nasse Straße mit Spiegelung (Render-Target 320x240, `_Z`, gespiegeltes Auto), Umgebungskarte mit `_Y`, Flares der Deckenlampen (Typ 9) und der Autolichter, Leerlauf-Orbit nach 30 s (9°/s), Kameras je Garagenkategorie, Ab- und Einfahrt beim Autowechsel, PLATFORM (nur im Underground-Magazin).

## Spielerprofile (07.12.2026, Karte 3534)

Dateien: `engine/frontend/profile_screens.*`, `text_entry.h`, `engine/game/profiles.*`. Quellen: Caliko06-Klon (Commit `78f6fc3`) `docs/re/gameflow.md` Abschnitte 6 und 7, `tools/re/save.py` (Dateien des Originals), `census/ghidra/decomp_0x401000_0x4a6800.c` (Konstruktor 0x417700, Profile::CreateNew 0x41cf40, Load 0x41d030, ProfileList 0x41d140 und 0x41d2a0, Delete 0x41dd60). Die Nachrichtenfunktionen des Profilbildschirms (0x4183b0), der Leiste (0x4e6f00) und des Hauptmenüs (0x4b3240) stehen nicht im Ghidra-Export und sind am Speicherabbild der eigenen Installation gelesen.

### Ablauf

- Die Startfolge des Originals (Tabelle 0x6fa1a4) endet mit `LS_Splash_PC.fng` und `MU_UG_NewOrLoad_PC2.fng`: die Profilwahl kommt vor dem Hauptmenü. `LS_Splash_PC` ist nicht gebaut.
- Zurück im Hauptmenü fragt in `GenericDialog.fng` (0xea9cda09, "This will log you out of the game", Cancel vorgewählt) und führt zur Profilwahl. `GenericDialog.fng` und `GenericOKDialog.fng` liegen in `Global/GLOBALB.BUN`.
- Nach einem Rennen bleibt das Profil geladen.

### Bildschirm

- `MU_UG_NewOrLoad_PC2.fng`: `NewProfile`, darunter fünf Zeilen `Player_DATA_01..05` mit den Knöpfen `menubar1..5`. Zuletzt benutzte Profile stehen oben. Mit Profilen ist das erste gewählt, sonst `NewProfile`. Hoch und runter rollt die Liste, über dem ersten Profil liegt `NewProfile`, kein Umlauf. Die Beschreibung wechselt zwischen "Enter new profile here" und "Load your existing profile".
- Leiste `PC_menubar.fng` mit Quit, Next und Delete Profile (die drei `*_tag`-Objekte des Pakets). Tasten Q (0x4e7067) und D (0x4e71e3).
- Delete fragt "Are you sure you want to delete the profile named %s?", Quit "QUIT TO WINDOWS ?", beide mit vorgewähltem Cancel. Zurück tut auf der Seite nichts.

### Namenseingabe

- Annehmen auf `NewProfile` öffnet das Feld im Knopf selbst. Höchstens 12 Zeichen (0x417700), nur A bis Z, a bis z und 0 bis 9 (TextEntry_HandleChar 0x411340; weitere Zeichen erlaubt das Spiel nur online). Rücktaste löscht, Pfeile links und rechts bewegen die Schreibmarke, Eingabe und Tab schließen ab, Escape bricht ab, ein leerer Name auch. Die Schreibmarke blinkt im Wechsel von 0,2 s.
- Erst wird die Höchstzahl von 30 Profilen geprüft ("Maximum number of profiles reached"), dann der Name ohne Groß und Klein ("Profile already exists, please enter a new profile.").

### Speichern

- Eigener Ordner `nfsu-profiles` neben der Exe: `profiles.txt` (Namen, zuletzt benutzt zuerst) und je Profil `profile-<Name>.txt` im Format der Karriere. Der Ordner des Originals wird nicht angefasst, dessen `.ugd`-Stände werden nicht gelesen.
- Gesichert wird wie bisher nach jeder Änderung, dazu beim Abmelden und vor dem Wechsel.
- Gibt es noch den Stand `nfsu-career.txt` aus der Zeit ohne Profile, bekommt ihn das allererste Profil als Kopie. Die Datei bleibt unverändert liegen. Das ist eine eigene Regel, das Original kennt den Fall nicht.
- Ein unbrauchbarer Stand wird vor dem Überschreiben als `.bad` aufgehoben.

### Testschalter

Profile gibt es nur beim normalen Spielen oder mit `-profiles <ordner>` (auch im Hintergrund). Mit `-career`, mit `-keys` ohne `-profiles` und in Hintergrundläufen läuft alles wie vorher ohne Profilwahl; `-event-id` verlangt `-career`; `-autopilot` legt seine Profile in einen eigenen Ordner. `-keys` kennt zusätzlich `type:<Name>`, `escape`, `delete` und `quit`, z. B. `-profiles .local/profile -keys accept,type:Max,accept`.

### Freischaltungen und Name

- Mit geladenem Profil gelten die Sperren des Schnellrennens von Anfang an (0x5a1630, 0x5a16f0). Acht Autos mit CarTypeInfo +0xc58 == 0 sind immer frei (0x4bc170), zwölf erst nach ihrem Event.
- Der Profilname ist der Fahrername in Ergebnis, Turnierwertung, Dragstatistik und Driftrangliste (im Original DriverInfo mit dem Namen aus 0x7588c4).

### Offen

- Am Bild geprüft sind nur die eigenen Aufnahmen (Bilderordner `3534/`, mit `-profiles`, `-keys` und `-shot`), ein Vergleich mit dem Original fehlt. Die beiden grauen Balken unten rechts stehen so im Paket; ob das Spiel sie ausblendet, ist nicht gelesen.
- Einstellungen (Ton, Kamera, Belegung) gelten für alle Profile (`nfsu.ini`); das Original führt sie je Profil (`.opt`, `.cfg`).
- `PC_LoadSave.fng` (mehrere Spielstände je Profil) ist nicht gebaut.
- Das Hauptmenü des Originals kann einmal "Driver Profile" mit "Create Profile" und "Load Profile" zeigen (0x4b325a); wann, ist nicht gelesen.
- Die Autolisten des Originals lassen gesperrte Autos weg (0x4bc170), die Engine zeigt sie mit Schloss.
- `PlayerName_P1` in `GarageMain.fng` zeigt im Original den Spielernamen (0x4b09ed), in der Engine weiter den Namen des Autos.
- Keine Maus (Zeilen anklicken, Rollpfeile).
- Tests: `profiles_names_and_saves`, `profiles_keep_the_save_from_before`, `profiles_name_entry_rules`, `frontend_profiles`, `frontend_profiles_list`, `frontend_profiles_off`.

## Optionen und Hauptmenü (07.12.2026, Karte 3517)

Gelesen an der Disassembly des eigenen Abbilds und an den Paketen; Funktionsnamen aus dem Caliko06-Klon (Commit `78f6fc3`, `census/names.tsv`, `docs/re/gameflow.md` Abschnitte 6 und 7).

### Hauptmenü

`Screen_MU_Main_PC::NotificationMessage` 0x4b3240: OPTIONS geht nach `MU_OptionsSelector_PC.fng`, STATISTICS nach `MU_UG_StatsScreen.fng`, CUSTOMIZE RIDE nach `MU_MainMenuCarCustomize.fng`, PLAY ONLINE nach `MU_Online_NetworkLogin.fng`. Die Beschreibung unter dem Menü setzt der Code je Knopf (0x4b31b0), das ist jetzt nachgebaut.

| Knopf | Hier |
|---|---|
| OPTIONS | Optionen (unten) |
| PLAY ONLINE | Meldung 0xd97a0791 "The master server is currently down. Please try again later." (die Server gibt es nicht mehr; Wahl des Textes ist unsere) |
| STATISTICS | Meldung 0xf3bd7d4e "Sorry, this feature is currently disabled." |
| CUSTOMIZE RIDE | Garage (`module-garage.md`); ohne Karrieredaten dieselbe Meldung |

STATISTICS ist nicht gebaut: der Bildschirm (0x4ea210) zeigt je Rennart Starts, Siege und Stilpunkte, dazu Niederlagen, Gesamtstrecke und Totalschäden aus Zählern des Fahrerprofils (0x7681a8 ff.). Der Karrierestand der Engine hält nur den Zustand je Event, daraus ließen sich keine richtigen Zahlen rechnen.

### Rubrikenwahl und Liste

Dateien: `engine/frontend/options_screens.*`, `menu_key.h`. Neun Knöpfe (0x4d4610) mit Beschreibung (0x4d44d0). EA GAMES TRAX, SAVE/LOAD, CREDITS und TRAILERS melden "disabled". Die Liste ist `MU_Options_PC.fng`: `Setup` 0x4d0b70 blendet alle zehn Zeilen aus, jede Rubrik zeigt ihre. Die Knöpfe `OptionName_N` reichen Highlight und Unhighlight mit Antwortart 1 an Balken und Beschriftung weiter; `PackagePlayer` wertet diese Art nicht aus, der Bildschirmcode tut es hier selbst.

| Rubrik | Zeilen (Fundstelle) | Wirkung |
|---|---|---|
| AUDIO (0x4d1f30) | Volume, Speech and Movie, Music, Sound Effects, Car, Tire Volume; Regler 0 bis 1 in Schritten von 0,1 auf zehn Balken, im Abbild alle 0,9 | wirksam = Gesamt mal Regler (0x5a4d13), sofort; je Regler eine Gruppe des Mischers (`docs/module-audio.md`) |
| CAMERA (0x4d2700) | Favorite Drive Camera: Far, Close, Bumper Cam (Plätze 0x758928); Jump Cameras: Regler 0 bis 255, Schritt 64 | Startansicht und Stufe der Sprungkamera |
| CAR (0x4d2820) | Transmission: Auto, Manual; Stability Control | Schaltung. Stability Control gibt es in der Physik nicht (Meldung) |
| CONTROLLER (0x4d2f60) | Controller Setup; Vibration | Tastenbelegung. Keine Kraftrückmeldung (Meldung) |
| DISPLAY (0x4d32e0) | Track Map Modes: 3-D (1), 2-D (3), Off (6), rechts herum 3-D, Off, 2-D (0x4d0760); Speedometer Units; Setup Player HUD; Configure Graphics Card; Leader Board | Karte, Tacho und Rangliste. HUD-Einrichtung fehlt (Meldung) |

Hinter "Configure Graphics Card" stehen die Anzeigeeinstellungen der Engine auf derselben Liste (Titel "GRAPHICS"): Window Mode, Resolution (die fünf Größen aus `PC_graphics.fng` und 1600x900, 1600x1200, 1920x1080), Integer Scaling, Borders. Das ist eine eigene Aufteilung: das Original wählt dort Detailstufe und Auflösung der Grafikkarte. Fenstermodus und Größe wirken beim Verlassen des Bildschirms.

### Tastenbelegung

`PC_keyboard_config.fng` und `PC_joypad_config.fng`: zwölf Aktionen, Tastatur mit erster und zweiter Taste (Primary, Secondary), Joypad mit einem Eingang. Hoch über die erste Zeile führt zu den Reitern, links und rechts wechselt dort Tastatur und Joypad. Enter wartet auf eine Taste bzw. einen Knopf, das Steuerkreuz oder eine bewegte Achse; Escape oder Rücktaste brechen ab; C stellt die Vorgaben des Reiters her. Eine Taste gehört immer nur einer Aktion. Der Reiter "Wheel" ist ohne Funktion, Lenkräder nutzen die Joypad-Belegung.

### Speichern

Alles liegt in `nfsu.ini` (`engine/config/settings.cpp`, Liste in `game_options.cpp`) und wird nach jeder Änderung geschrieben, nicht in Hintergrundläufen (die Anzeige beim Verlassen der Grafik). `-keys` kennt zusätzlich `key:<Name>` für die wartende Tastenbelegung.

### Annahmen und Abweichungen

- Tastennamen sind eigene englische Namen; woher das Spiel seine nimmt, ist nicht gelesen.
- Bedienung der Belegung (Reiterzeile, C für Vorgaben, eine Taste nur einmal) ist eigene: das Original wird dort mit der Maus bedient (`InitKeyboardConfig` 0x413a70 nicht vollständig gelesen).
- Die Sprungkamera rastet auf 0, 64, 128, 192, 255; der Regler des Spiels rechnet gleitend mit Schritt 64 und Anschlag.
- Vorgabe der Tachoeinheit ist KM/H wie bisher.
- Vorgabe der Verfolgerkamera ist Far wie bisher in der Engine. Im Speicherabbild steht der zweite Platz (Close, `[0x758938]` = 1); eine Stelle, die die Vorgabe setzt, ist nicht gefunden, das Abbild kann also eine Wahl des Spielers zeigen. Auch die übrigen Vorgaben (Lautstärken 0,9, Sprungkamera 128, Karte 3-D) stammen aus dem Abbild, nicht aus einem Initialisierer.

### Prüfung

`nfsu_test options_` (Schreibweise der ini, Wirkung auf die Eingabe, alle Bildschirme und Meldungen auf den Originalpaketen). Bilder im Bilderordner `3517/`, aufgenommen mit `-keys` und `-shot`.

## Abspann (07.12.2026, Karte 3542)

`frontend/credits_screen`: OPTIONS, CREDITS zeigt `Credits.fng`. Die Zeilen sind `CREDITS_LINE_00000` bis `00999` aus den Sprachtexten, ohne 766 bis 781 (0x4d6f40). Sie laufen von y = 240 mit 30 Einheiten je Sekunde nach oben (0x6b6ae4) und verschwinden über y = -250 (0x6ccc84). Vorsilben `$HEADERBIG$` und `$HEADERSMALL$` sind Überschriften (Farbe 0xa0cfe9f2, Namen 0xc8549ab4). Die Objekte `NameLine` des Pakets sind der Vorrat an Textfeldern. Zeilenabstände sind eigene Werte.

Nach dem Finale zeigt das Original (Event 113): Film `19_FIN` (`MU_UG_NewCareerExtroFMV.fng`), dann das Untergrundmenü mit dem Glückwunschdialog (0xb0e803e8), nach OK `MU_UG_RankScreen.fng`. Den Abspann startet es dort nicht von selbst; er liegt nur unter OPTIONS, CREDITS (0x4d4610). Nach OK kommt die Rangliste (Abschnitt "Rangliste"), von dort führt Zurück in den Knotenpunkt, ohne die Meldung noch einmal zu zeigen.

## Rangliste (09.12.2026, Karte 3367)

`frontend/rank_screen`: RANKINGS im Knotenpunkt und die Meldung nach dem Finale öffnen `MU_UG_RankScreen.fng` (Konstruktor 0x4e9ce0, Show 0x4e9e90, Tasten 0x4ea090; Dekompilat im Caliko06-Klon, `census/ghidra/decomp_0x4a6800_0x54c000.c`). Vier Seiten (Links, Rechts; Pfeile `mouse_over_L` und `mouse_over_R` an den Enden aus), Überschrift je Seite ist der Sprachtext aus der Tabelle 0x6fa18c im Objekt `RaceMode_DATA` (Seite 1 Circuit, Seite 2 Drag, die beiden anderen nicht angesehen).

Jede Seite zeigt zehn Plätze (`RANK_DATA_nn`, `PLAYERNAME_DATA_nn`). Die Namen stammen aus der Fahrertabelle in `FrontB.lzc`, Chunk 0x34a03 (`assets/character_roster.h`, Caliko06 `docs/re/assets.md`): 64 Namen zu 12 Byte, dann je Event 44 Byte mit vier Listen zu zehn Fahrernummern (Reihenfolge der Kategorien 0, 2, 3, 1). Die Zeile wählt das höchste gewonnene Event, das kein Safety Race ist (`Career::last_won_event`, 0x5a2690; das Finale 113 nimmt die Zeile 0x70). Platz 1 steht in der Liste zuletzt. Der Spieler steht auf dem Platz, den der beste Sieg der Kategorie unter den Events der Art 6 bringt (`+0x34` Kategorie, `+0x36` Platz, `Career::url_rank`, 0x5a1340); ohne Sieg fehlt er in der Liste und `UNRANKED_GROUP` zeigt unter ihr seinen Namen. Die Spalte `CARNAME_DATA_nn` füllt das Original nicht.

Noch offen im Knotenpunkt: MAGAZINES (`MU_UG_MagazineScreen.fng`). Test: `nfsu_test rank_`.

## Statistik (10.12.2026, Karte 3367)

`frontend/stats_screen`: STATISTICS im Hauptmenü und im Knotenpunkt öffnet `MU_UG_StatsScreen.fng` (StatsScreen 0x4ea210, Seitenzeilen 0x4ea560..0x4ea98b). Fünf Seiten, Links und Rechts blättern, Zurück geht dorthin, woher der Bildschirm geöffnet wurde. Überschrift im Objekt `0xa9205bd8`, Zeilen `STATSTYPE_DATA_nn` (Beschriftung aus der Sprachdatei) und `STATS_DATA_nn` (Wert, `%d`; die Strecke `%3.2f`):

| Seite | Zeilen |
|---|---|
| CIRCUIT, SPRINT, DRIFT | Starts, Wins, Style Points der Art |
| DRAG | Starts, Wins, Style Points, Times Totaled |
| GLOBAL | Starts, Wins, Losses, Overall Win Percentage, Total Mileage, Total Style Points |

Die Gewinnquote ist Siege durch Starts mal 100, abgeschnitten (0x4ea8e1..0x4ea911). Die Strecke rechnet Meter mal 0,001 (km), in Meilen mal 0,6213 (0x4ea92f; hier gilt die Option Speedometer units mph als Meilen, die Zuordnung des Optionsbytes `0x7588e0` ist nicht belegt).

Die Zähler des Originals liegen bei 0x7681a8..0x768204 und werden von keiner Stelle mit absoluter Adresse geschrieben, nur der Bildschirm liest sie. Wann das Original zählt, ist deshalb nicht belegt. Die Engine zählt einmal je beendetem Rennen (`game/race_stats.h`, `PostRace`): ein Start, ein Sieg bei Platz 1 (im Drift ein Sieg der Wertung), die Style-Punkte des Rennens nach Ruf, ein Totalschaden im Drag und die Strecke des Spielers (`RaceSimulation::player_meters`). Ein neu gestartetes Rennen zählt nicht doppelt. Die Zähler stehen als Zeile `stats` im Karrierestand (alte Stände ohne sie laden mit Nullen). Test: `nfsu_test stats_`.

## Willkommenstext (10.12.2026, Karte 3367)

GO UNDERGROUND ohne Karriere im Profil öffnet wie im Original (Handler 0x4b3513..0x4b35b6) zuerst `MU_UG_Explained.fng` (Bildschirm 0x4b38d0, Tastenbehandlung 0x4b37d0). Das Paket hat `TheText` (Sprachtext "Welcome to Underground Mode!..."), `Accept_button` und `Backbutton`; der Fokus startet auf Accept. Accept startet den Prolog, Exit oder Zurück geht ins Hauptmenü ohne Karriere. Mit gewonnenem Event 0 bleibt es beim direkten Knotenpunkt. Der Autopilot drückt Accept. Test: `nfsu_test career_welcome`.

## Prolog und erstes Auto (10.12.2026, Karte 3367)

Ablauf nach dem Original (Handler 0x4b3513, `StartRaceFromEvent` 0x4b5df0, `MU_UG_NewCareerFMV` 0x4e8180, `MU_UG_NewCareerExtroFMV` 0x4e86d0, `ChooseCareerCar` 0x4c3db0): Accept im Willkommenstext legt die Karriere an (`Career::begin_prolog`: alles zurück, Event 0 gestartet, noch kein Auto) und meldet über `take_career_start()` das Rennen. `app/menu_mode` zeigt den Film `01_DAY` und fährt Event 0 (Strecke 1003, zwei Runden) über den allgemeinen Karrierepfad. Das Spielerauto erzwingt das Event (`CareerEvent::forced_car`, EventDesc +0xd0, ein Preset mit Anbauteilen); `career_entrants` setzt es ein, `career_race_request` reicht seine Teile ans Rennen. Nach dem Rennen läuft der Film `02_FAN_S` bei Sieg (im Prolog mit Suffix `_S`, `story_won_film` in `app/post_race`), bei Niederlage der Name ohne Suffix; dann der Hauptbildschirm der Karriere (`CareerScreens::hub`): nach einem Sieg ohne Auto `MU_UG_ChooseCareerCar.fng` (`Screen::UgChooseCar`), nach einer Niederlage das Hauptmenü, sonst der Knotenpunkt.

Autowahl: Pfeile links und rechts blättern durch die Autos, die frei oder freigeschaltet sind und höchstens so viel kosten wie das Bargeld (Auswahl nach 0x4c42d0 nicht vollständig belegt, hier so gebaut); `CarCost` zeigt "Cost:" und den Preis; Accept bucht das Auto (`Career::buy_car`, wie `Career::BuyCar` 0x5a2540) und geht in den Knotenpunkt, Zurück tut nichts, weil das erste Auto fehlt. Der Entwicklerschalter des Originals ([0x735e74]) heißt hier `FrontEndFlow::set_skip_prolog`: GO UNDERGROUND legt die Karriere dann wie vorher ohne Prolog an (Tests). Der Autopilot spielt den Prolog wie ein Mensch. Tests: `nfsu_test career_prolog`, `autopilot_menus`.

Offen: Bedeutung des Worts [0x76026c] (Suffix `_E` statt `_S`), Verhalten nach verlorenem Prolog im Original (hier Hauptmenü, die Karriere bleibt mit Event 0 im Status verloren, GO UNDERGROUND zeigt wieder den Willkommenstext), Untertitel (`SubTitleString`).

## Pausemenü und Ergebnis (07.12.2026, Karte 3535)

Gelesen an der Disassembly des eigenen Abbilds und an den Paketen aus `INGAMEB.BUN`; Funktionsgrenzen aus dem Dekompilat im Caliko06-Klon (Commit `78f6fc3`, `census/ghidra/decomp_0x4a6800_0x54c000.c`, ab 0x4bd900) und `docs/re/gameflow.md` Abschnitt 6.

### Liste und Rubriken

`frontend/pause_menu` führt `MU_Pause_PC.fng` (Resume Race, Restart, Options, Leave Race). Options öffnet `MU_PauseOptionsSelector.fng` und je Rubrik `MU_PauseOptions_PC.fng`; die Logik ist `options_screens` mit `set_race`, also dieselbe wie im Hauptmenü. Die Überschrift ist der Sprachtext `MU_PAUSE_<RUBRIK>` (0x4c0aa0). Rubriken nach dem Handler 0x4c28c0:

| Rubrik | Zeilen (Fundstelle) | Hier |
|---|---|---|
| Audio (0x4c1b50) | Volume, Music, Speech and Movie auf den Schiebereglern 4, 5, 3 | sofort an den Mischer; Effekte, Auto und Reifen stehen nur im Hauptmenü |
| Camera (0x4c1ca0) | Favorite Drive Camera, Jump Cameras | die Kamera wechselt schon hinter dem Menü |
| Car (0x4c1dc0) | Transmission (im Drag "Shift Assist"), Stability Control | Schaltung sofort; Schalthilfe und Stabilitätskontrolle gibt es nicht |
| Controller (0x4c1e80) | Vibration | keine Kraftrückmeldung. Dazu "Controller Setup" (Ergänzung, siehe unten) |
| Display (0x4c1ed0) | Gauges, Customize, Rearview Mirror, Track Map Modes | Tacho und Karte sofort; Customize fehlt, die Spiegelzeile ist weggelassen |
| HUD (0x4c20e0) | Split Time, Position, Leader Board, Lap Info, Score | Platz, Rangliste und Runden sofort; Zwischenzeit fehlt, die Zeile Score ist weggelassen |

Die Schalter der Anzeige sind Bits in `Player+0x30`, gelesen an den Zeilen-Handlern: Gauges 0x40 (0x4bf4a0), Position 0x10 (0x4bfcb0), Lap Info 0x100 (0x4bfd90), Leader Board 0x200 (0x4bfe70), Split Time 0x4 mit Auswahl der Vergleichszeit (0x4bff40). Am Tacho-Bit hängen nach der Maske 0x42e620 auch Nitro, Driftanzeige und Motorhitze: "Gauges: Off" blendet im Drift und im Drag auch diese aus.

Rubrik 6 (EA Trax) hat in der Rubrikenwahl keinen Knopf, "Debug" (7) ist ausgeblendet. Was es nicht gibt, meldet `GenericOKDialog.fng` (aus `GLOBALB.BUN`) mit demselben Text wie im Hauptmenü.

Neue Schlüssel in `nfsu.ini` (und damit Felder im Launcher): `hud_gauges`, `hud_position`, `hud_leader_board`, `hud_lap_info`, je `on` oder `off`. Die Zeile "Leader Board" unter OPTIONS, DISPLAY im Hauptmenü stellt jetzt denselben Wert. Gespeichert wird nach jeder Änderung wie im Hauptmenü, nicht in Hintergrundläufen.

### Bedienung

Pfeile wählen, links und rechts ändern, Enter bestätigt, Rücktaste geht eine Ebene zurück. Escape und die belegte Pausetaste gehen auch eine Ebene zurück und setzen auf der Liste das Rennen fort. Auf der Liste selbst tut die Rücktaste nichts, weil sie im laufenden Rennen das Rennen verlässt. `-keys` wirkt jetzt auch im Rennen: `pause` hält an, die übrigen Menütasten gehen ins Pausemenü.

### Ergebnis

`frontend/race_results` baut die Zeilen aus der Simulation (Zeit, Abstand, beste Runde, Driftpunkte) und führt die Seiten Ergebnis, Drag-Statistik, Gesamtwertung und `PostRaceMenu`. `app/post_race` trägt nur die Etappe ein und macht aus dem Ausgang den Moduswechsel.

### Annahmen und Abweichungen

- **Tastenbelegung im Rennen:** Für die Rubrik Controller zeigt das gelesene Original nur "Vibration". "Controller Setup" mit `PC_keyboard_config.fng` und `PC_joypad_config.fng` (aus `FrontB.lzc`) ist eine Ergänzung. Dass der Ausgang der Belegung (0x4159a0) nach `MU_PauseOptions_PC.fng` sucht, spricht dafür, dass auch das Original sie von dort erreicht; auf welchem Weg, ist nicht gelesen.
- **Rangliste:** Nach 0x42e620 braucht sie die Option 0x78a3f9 und das Bit 0x200 des Spielers. Die HUD-Zeile der Pause schaltet das Spielerbit (0x4bfe70); ob die Zeile unter OPTIONS, DISPLAY im Hauptmenü die andere Option stellt, ist nicht gelesen (Annahme). Hier stellen beide Zeilen denselben Wert `hud_leader_board`.
- Das Original wählt die HUD-Zeilen je Rennart (0x4c2000 ff.); hier stehen immer dieselben vier.
- "Spiegel" zeigt das Original nur unter einer Bedingung (vermutlich Stoßstangenkamera), die Engine hat keinen Rückspiegel.
- Das Original fragt vor Restart und Leave Race nach (`MU_PauseConfirm.fng`), hier nicht.
- Hinter der Tastenbelegung wird die Rennanzeige nicht gezeichnet (eigene Wahl: die Pakete dunkeln nichts ab).

### Prüfung

`nfsu_test pause_` und `nfsu_test results_`: Menütasten, Wirkung der Änderungen, Ausblenden in der Anzeige, alle Rubriken auf den Originalpaketen, Ergebniszeilen eines gefahrenen Dragrennens und die Seitenfolge im Turnier, alles ohne D3D. Aussehen und Verdrahtung in `app/race_mode` brauchen Grafik: Bilder aller Bildschirme im Bilderordner `3535/`, aufgenommen mit `-mode race -keys pause,... -shot` im Hintergrundmodus (Kamerawechsel und "Gauges: Off" wirken im laufenden Spiel).

