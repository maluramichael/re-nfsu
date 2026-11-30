# XP-Build: eigene Engine für NFSU

Karte #3253. Auftrag von der Autor (30.11.2026): eine eigene Engine in C++ nur für Windows XP, aufgebaut auf dem Wissen aus dem Browser-Port von Caliko06. Der frühere Weg (SafeDisc-Analyse, Hook-DLL, Ghidra-Projekt) ist aufgegeben und aus dem Repo entfernt (Commit "Neuanfang"), er steht nur noch in der Git-History.

## Ziel

Ein eigenständiges Spiel: `nfsu.exe` startet auf XP-Testrechner (XP SP3) aus dem Spielverzeichnis, lädt die Original-Spieldaten und zeigt mindestens das Hauptmenü und ein fahrbares Rennen. Kein Code aus `Speed.exe` läuft, keine Hooks, keine Original-DLLs. Am Ende reicht es, `nfsu.exe` ins Spielverzeichnis zu legen (oder `Speed.exe` damit zu ersetzen) oder sie über einen Launcher mit `-data <spielverzeichnis>` zu starten.

Anspruch an den Code (der Autor): gut wartbar, sauber, modern. Klare Module mit festen Grenzen, RAII für alle Ressourcen, Fehler als Ausnahmen mit lesbarer Meldung, jede Formatannahme mit Herkunft im Kommentar.

## Grundlage

Caliko06 hat `Speed.exe` statisch nach C übersetzt und dabei die Formate und Abläufe dokumentiert. Davon übernehmen wir nur das Wissen, nicht den übersetzten Code (der ist Maschinencode in C-Form und würde wieder die Exe brauchen). Klon: `../_extern/nfsu-browser`, Commit `78f6fc3`.

| Bereich | Quelle bei Caliko06 |
|---|---|
| Chunk-Format, Ladertabelle, alle Chunk-IDs | `docs/re/assets.md`, `tools/re/chunks.py` |
| Kompression JDLZ | `tools/census/jdlz.py` |
| Texturen (TPK) | `docs/re/assets.md` Abschnitt "Textures", `tools/re/tpk.py` |
| Modelle (Solids, Mesh, Vertex 36 Byte) | `docs/re/car_assets.md` Abschnitt 1 und 3 |
| Strecke, Kollision, Streaming, Route | `docs/re/track.md` |
| Fahrphysik | `docs/re/physics.md`, `accel.md`, `tuning.md` |
| Kamera | `docs/re/camera*.md` |
| Renderer, Effekte, Materialien | `docs/re/render.md`, `render_pc.md` |
| Spielablauf, Menüs (FEng) | `docs/re/gameflow.md`, `frontend_menu.md`, `mode_menu.md` |
| KI, Verkehr | `docs/re/race_ai.md`, `traffic*.md` |
| Ton | `docs/re/sound.md` |
| Namen je Adresse | `census/names.tsv` (7.584 Zeilen) |

Wo die Notizen nicht reichen, liegt das komplette Ghidra-Dekompilat im Klon (`census/ghidra/decomp_*.c`), nur zum Lesen.

## Technik

- C++17, CMake, Visual Studio 2022 mit Toolset v141_xp, Win32, statische Runtime, Windows SDK 7.1A. Mindestversion 5.01 (XP). Bauen: `pwsh -File tools/build.ps1`.
- Grafik: Direct3D 9 (`d3d9.dll`, auf XP mit DirectX 9.0c vorhanden). Kein D3DX: Matrizen und Texturladen selbst, DXT1/3/5 direkt als `D3DFMT_DXT*`.
- Eingabe: Win32-Tastaturnachrichten hinter `InputSource` (`game/player_input`), DirectInput 8 für Lenkräder und Pads kommt als zweite Quelle.
- Ton: DirectSound 8 (`DSOUND.dll`, nur Ordinal 11 = `DirectSoundCreate8`), eigener Mischer.
- Keine Abhängigkeit, die XP nicht hat (keine neueren CRT-DLLs, keine API ab Vista). Prüfen mit `dumpbin /imports` und `/headers` (siehe "XP-Prüfung").
- Spieldaten: Pfad per Kommandozeile oder das Verzeichnis der Exe. Lokale Teilkopie zum Entwickeln in `.local/game/`.
- Welt: rechtshändig, x vorn, y links, z oben (Kollision x/y eben). `Mat4::look_at` bildet sie auf den linkshändigen D3D-Ansichtsraum ab (x = vorn x oben), seit der Integration seitenrichtig und gleich `world_view_matrix`. Culling ist für Welt und Autos aus (world*.efx), die umgedrehte Wicklung stört deshalb nicht.

## Aufbau

Abhängigkeiten nur von oben nach unten: `app` → `frontend`, `game`, `scene`, `audio` → `physics`, `gfx`, `platform` → `assets` → `core`. `assets` und `physics` kennen kein D3D, `gfx` kennt keine Dateiformate, `game/race_simulation` läuft ohne Grafik.

| Ort | Inhalt | Doku |
|---|---|---|
| `engine/core/` | `bytes.h`, `hash.h` (bStringHash), `file`, `log`, `math.h` (Vec3, Mat4 wie D3D) | |
| `engine/assets/` | Chunk-Baum, JDLZ, TPK, Solids, Sektionen (`scenery`, `scenery_lod`), Streaming-Tabellen (`track_stream`), Rennroute, Zonen, Marker, Streckenliste und Karriere (`track_data`), Kollision (`collision`), Teile-Datenbank (`car_parts`), Marker (`solid_markers`), Texturflags und Material | `module-race.md`, `module-collision.md`, `module-car_visual.md`, `module-world_render.md` |
| `engine/physics/` | `ground.h` (Vertrag GroundSource), `track_collision` (GroundSource, Wände, Kugelkontakte), `car_info` (CarTypeInfo 0x34600), `vehicle` (PhysicsMover 0x4774a0) | `module-collision.md`, `module-vehicle.md` |
| `engine/game/` | `route`, `race` (RaceManager), `ai_driver`, `player_input`, `race_simulation` (Integration ohne Grafik) | `module-race.md`, `module-vehicle.md` |
| `engine/scene/` | `city` (Stadt nach den Regeln des Spiels), `world_view`, `car_model`, `chase_camera`, `free_camera` | `module-world_render.md`, `module-car_visual.md`, `module-vehicle.md` |
| `engine/gfx/` | `device`, `texture_cache`, `model` (Welt), `car_mesh` (Auto) | |
| `engine/frontend/` | FEng-Pakete, Abspieler, Renderer, Schriften, Sprachtexte, Ablauf Hauptmenü → Quick Race → Strecke | `module-frontend.md` |
| `engine/audio/` | EA-XA, Strom- und Soundbänke, Mischer, DirectSound-Ausgabe | `module-audio.md` |
| `engine/validation/` | D3D-freie Teile von `nfsu_validate` (Bestand, Dateiprüfung, Szenarien, PNG, Bericht) | `module-validation.md` |
| `engine/platform/` | `window` (Win32-Fenster, Tasten) | |
| `app/` | `nfsu.exe`: `main.cpp` (Hauptschleife, `-shot`), `mode.h` (Schnittstelle), `menu_mode`, `race_mode`, `viewer_modes` (track, car), `game_audio`, `options`, `wall_overlay` | dieses Dokument |
| `validate/` | `nfsu_validate.exe`: Offscreen-Rendering aller Autos und Strecken, Szenarien, Bericht | `module-validation.md` |
| `tests/` | `nfsu_test.exe`: alle Leser und Module gegen die echten Dateien | |
| `tools/` | `build.ps1`, `validate.ps1`, `shots.ps1` (jeder Modus mit `-shot`, PNG), `fetch-game.ps1`, `run-XP-Testrechner.ps1` | |

## nfsu.exe

```
nfsu.exe [-data <spielverzeichnis>] [-mode menu|race|track|car] [-track 1001] [-car RX7]
         [-paint GLOSS_L1_COLOR03] [-rim BBS_STYLE01_17_23] [-laps 2] [-opponents 3] [-reverse]
         [-autodrive] [-mute] [-walls] [-cam x,y,z,kurs,neigung] [-keys accept,accept,accept]
         [-quit <s>] [-shot <datei.bmp> [-shot-at <s>]]
```

| Modus | Inhalt | Tasten |
|---|---|---|
| `menu` (Standard) | Hauptmenü aus `FrontB.lzc`, QUICK RACE → Modus → Strecke, Enter startet das Rennen. Nach dem Ziel (6 s) oder mit der Rücktaste geht es zurück ins Menü. Scheitert das Menü beim Laden, startet `race` | Pfeile, Enter, Rücktaste |
| `race` | Strecke mit Stadt und Himmel, Spielerauto (car_visual) mit Fahrphysik auf der Streckenkollision, Verfolgerkamera, bis zu 3 KI-Gegner, Countdown, Runden, Platz, Falschfahrt, Zurücksetzen, Motor- und Musikton. Runde, Platz, Zeit und Tempo stehen im Fenstertitel, der Stand aller Autos alle 5 s in `nfsu.log` | Pfeile fahren, Umschalt Handbremse, A/Z schalten, C Kamera, R zurücksetzen (Tabelle 0x702c98) |
| `track` | Stadt einer Strecke mit freier Kamera, Spielerauto steht am Start. `-walls` zeichnet die Kollisionswände, `-cam` setzt die Kamera | W/A/S/D, Q/E, Pfeile, Umschalt |
| `car` | ein Auto zum Ansehen, Kamera kreist | Pfeile |

`-autodrive` lässt die KI das Spielerauto fahren, `-keys` drückt Menütasten im Abstand von 0,8 s. Beides dient Läufen ohne Tastatur. Escape schließt das Fenster (platform/window). Läufe mit `-shot` oder `-quit` zeigen bei Fehlern kein Meldungsfenster, der Fehler steht in `nfsu.log`.

## Meilensteine

Jeder Meilenstein endet mit einem Lauf auf XP-Testrechner und einem Screenshot unter `~/.claude/screenshots/re-nfsu/3253/`.

| Nr | Inhalt | Fertig, wenn |
|---|---|---|
| 1 | Fenster, D3D9-Gerät, Chunk-Leser, JDLZ, TPK, ein Auto-Modell mit Texturen, Kamera dreht um das Auto | RX7 steht texturiert im Fenster auf XP-Testrechner |
| 2 | Strecke: Sektionen aus `STREAML1RA.BUN` (0x80034100) mit Platzierungen und Solids, freie Kamera | ein Stück Olympic Square ist zu sehen |
| 3 | Kollision (0x34130..34), Auto fährt mit einfacher Physik auf dem Boden, Verfolgerkamera | Auto lässt sich mit der Tastatur über die Strecke fahren |
| 4 | Physik nach `physics.md`, Route und Runden (0x34148/49), Zeitmessung | eine Runde wird gezählt |
| 5 | Ton (Motor), DirectInput, Gegner auf der Ideallinie | Rennen gegen KI bis zum Ziel |
| 6 | Hauptmenü aus den FEng-Paketen (0x30203/0x30210), Streckenwahl, Rennen starten | vom Menü ins Rennen und zurück |

## Stand (30.11.2026, Integration der acht Pakete auf Build-Rechner)

Alle Läufe dieses Stands auf Build-Rechner (Windows 11, RTX 3090). Auf XP-Testrechner (XP) ist der Stand nach der Integration noch nicht gelaufen; die XP-Tauglichkeit ist nur über die Importe und den PE-Kopf geprüft.

| Nr | Stand |
|---|---|
| 1 | erledigt, auf XP-Testrechner gelaufen (Screenshot `nfsu-20261130-153153.png`). Seit car_visual: Serienauto aus der Teile-Datenbank mit Rädern, Lack aus Lackteil und DOORLINE, Fenster und Lichter über die Texturumleitung (`20261130-165722-nfsu-car.png`) |
| 2 | erledigt auf Build-Rechner: Stadt mit Streckendaten (Sektionswahl über Grenzpolygone 0x446400, Detailstufen, Himmel, Straße mit richtigem Alpha), seitenrichtig (`20261130-165722-nfsu-track.png`). XP-Testrechner offen |
| 3 | erledigt auf Build-Rechner: Streckenkollision aus TRACKB, Fahrphysik nach PhysicsMover, Verfolgerkamera, Wände über Kugelkontakte (`20261130-165722-nfsu-race-start.png`, `-race-1102.png`). Mit der Tastatur auf Build-Rechner nicht gefahren (Läufe ohne Tastatur), Fahrt über `-autodrive` |
| 4 | erledigt auf Build-Rechner: Runden und Ziel werden gezählt. Headless (`race_sim_1001_circuit`): vier Autos fahren eine Runde 1001 ohne Rücksetzung, Ziel nach 152 bis 202 s. Im Spiel (`nfsu.exe -mode menu -keys accept,accept,accept -autodrive -laps 1`): ECLIPSE 2:31.89, CIVIC 2:37.64, FOCUS 2:41.14, RX7 3:22.36 |
| 5 | teilweise: Rennen gegen drei KI-Gegner bis ins Ziel (siehe 4), Motorschleife mit Tonhöhe nach Drehzahl und Rennlied über DirectSound (Log `Ton: Motor Familie 1`), noch nicht angehört. DirectInput fehlt. Die KI ist eine eigene Routen-KI, nicht die Straßennetz-KI des Spiels |
| 6 | erledigt auf Build-Rechner: Hauptmenü → QUICK RACE → CIRCUIT → Market Street → Rennen 1001 → nach dem Ziel zurück ins Hauptmenü, belegt im Log `20261130-nfsu-menu-race-menu.log` und den Bildern `-menu.png`, `-menu-track.png`, `-menu-race.png` |

Bilder dieses Stands: `%USERPROFILE%/.claude/screenshots/re-nfsu/3253/20261130-165722-nfsu-*.png` (car, car-skyline, track, track-walls, menu, menu-track, default, race-start, race-drive, race-1102, menu-race), erzeugt mit `pwsh -File tools/shots.ps1 -Copy <ordner>`.

## Integration (30.11.2026)

Acht Pakete aus parallelen Worktrees, nacheinander mit `git merge --no-ff` auf master: collision, vehicle, car_visual, world_render, race, frontend, audio, validation. Textkonflikte gab es keine, aber diese Bruchstellen:

| Befund | Beleg | Lösung |
|---|---|---|
| world_render (`assets/track_stream`) und race (`assets/track_data`) hatten je ein `nfsu::TrackInfo` mit `load_track_infos`, LNK2005. Dazu deutete world_render +0x74 als Himmels-Hash, race und frontend als Modusmaske | Linkerfehler nach dem Merge von race | eine Fassung in `track_data` (mehr Felder, +0x74 Modusbits), Commit `8ff0b3a`. Die Merges von frontend, audio und validation liefen vor diesem Fix, der Bau dazwischen war rot |
| `Mat4::look_at` spiegelte die Welt links/rechts | world_render (SGN_SPEEDLIMIT45), car_visual (Bildtest mit Spiegelmatrix) | `look_at` wie `world_view_matrix`, Test `Mat4::look_at gleich world_view_matrix`, Spiegelmatrix im Autotest entfernt |
| Echte Wände (Flag 2) erreichte die Fahrphysik nicht: `GroundSource` liefert nur Boden, `Vehicle` hatte keinen Weg für Kontakte von außen | module-collision.md, module-vehicle.md "Wände wirken nur, solange das Auto aufliegt" | `Vehicle::resolve_contact`, zwei Kugeln je Auto (vorn, hinten, r = 1 m), nur der tiefste Kontakt je Kugel |
| Die Route läuft an Kurven über den Gehweg und an Parks bis rund 35 m quer durch Flächen ohne Boden (1001 bei 2108..2236 m), auf geteilten Straßen über den Mittelstreifen. Die KI fuhr in Wände | Sichtprüfung `-walls` auf 1102 bei (1443, -290): Wände liegen genau auf dem Gehweggeländer, Routenknoten 4 dahinter | `AiDriver::build_line`: je 2 m die kleinste seitliche Verschiebung bis 40 m, die Boden hat, 1,6 m von Wänden entfernt und vom vorigen Punkt ohne Wand erreichbar ist; dazu Sichtprüfung des Zielpunkts |
| `Vehicle` blieb an einer steilen Bodenkante (eigene Regel `is_wall` des Kollisionsmoduls) für immer stehen, wenn es davon wegfuhr | 1001 bei (1414, -925): Position fest, Tempo wächst | nur zurück auf die alte Stelle, wenn das Auto in den Hang hinein fährt |
| Im Countdown legte die Automatik bei Bremse und Stillstand den Rückwärtsgang ein, Autos fuhren rückwärts | Log: bei LOS alle Autos in Gang -1 mit bis 35 km/h | Countdown hält mit der Handbremse |
| Szenario `rennstart_1001` erwartete 423 Sektionen, `City` ohne Strecke lässt seit world_render die 17 Rennüberlagerungen 2601..2699 weg | nfsu_validate: "ist 406" | Erwartung 406 mit Begründung |

Eigene Regeln der Integration (nicht aus Speed.exe) stehen in `engine/game/race_simulation.h`: Wandkontakt über Kugeln, Handbremse im Countdown, KI-Linie und Sichtprüfung, Zurücksetzen festgefahrener KI-Autos (8 s ohne 10 m Weg, auf den Routenpunkt 30 m voraus). Rückwärts fährt die KI über die Bremse, weil die Automatik in `vehicle.cpp` erst bei Stillstand und Bremse den Rückwärtsgang einlegt und dann Gas und Bremse tauscht.

## Prüfung

| Prüfung | Ergebnis (30.11.2026, Build-Rechner) |
|---|---|
| `pwsh -File tools/build.ps1` | baut `nfsu.exe`, `nfsu_test.exe`, `nfsu_validate.exe` unter `/W4 /WX` |
| `nfsu_test.exe .local/game` | BESTANDEN: 87 Fälle, 631 Prüfungen, 0 Fehler, 7 s |
| `pwsh -File tools/validate.ps1` (8 Instanzen, 11 s) | 254 Dateien (253 fehlerfrei), 215.451 Chunks, 27.458 Texturen, 18.148 Solids, 593 Sektionen, 29.715 Platzierungen, 327 Prüfobjekte, 360 Bilder, 2 Fehler (beide `STREAML1RX.BUN` TRN_GUARDRAIL_01, Strecke 1099), 49 Warnungen |
| `pwsh -File tools/shots.ps1` | alle elf Läufe Exit 0 mit Bild |

### XP-Prüfung

`dumpbin` aus `MSVC/14.16.27023/bin/Hostx64/x86` (`/headers` braucht `mspdbcore.dll` aus `Hostx64/x64` im PATH):

| Exe | Importe | Betriebssystem/Subsystem |
|---|---|---|
| `nfsu.exe` | `d3d9.dll` (Direct3DCreate9), `DSOUND.dll` (Ordinal 11), `KERNEL32.dll`, `USER32.dll` | 5.01 / 5.01, Windows GUI |
| `nfsu_test.exe` | `d3d9.dll`, `DSOUND.dll`, `KERNEL32.dll`, `USER32.dll` | 5.01 / 5.01, Konsole |
| `nfsu_validate.exe` | `d3d9.dll`, `KERNEL32.dll`, `USER32.dll` | 5.01 / 5.01, Konsole |

Die 109 importierten Funktionen von `nfsu.exe` enthalten keine der geprüften Vista-Funktionen (GetTickCount64, SRW-Locks, Condition Variables, `*Ex`-Varianten von CreateEvent, InitializeCriticalSection, CompareString, FlsAlloc und andere). `nfsu_test.exe` importiert DSOUND, weil `nfsu_engine` es öffentlich linkt (audio); auf XP ist es vorhanden.

## Offene Punkte

Aus den Paketen (Einzelheiten in den Moduldokus) und der Integration, nach Wichtigkeit:

**Lauf auf XP**
- Der integrierte Stand ist auf XP-Testrechner noch nicht gelaufen (`tools/run-XP-Testrechner.ps1`). Ton dort gar nicht geprüft; Mischer dekodiert unter der Sperre aus der eingeblendeten 133-MB-Datei, auf XP-Testrechners Festplatte beim Stadt-Streaming nicht getestet.

**Fahren und KI**
- Die KI ist eine eigene Routen-KI mit Ausweichlinie, nicht die Straßennetz-KI des Spiels (0x34121/22, race_ai.md). Sie schneidet Kurven, gerät an Ecken ins Schleudern und meldet am Start kurz Falschfahrt.
- Keine Kollision zwischen Autos.
- Wandreaktion des Spiels (Aufrufer von 0x440e00/0x440d30) unbekannt, Abprallen und Gleiten sind eigene Werte.
- Fahrphysik: Nitro fehlt, Federung und Radträgheit angenähert, Teilgas unter etwa 50 % gibt negatives Motormoment, kein Belagtyp je Fläche, Lenkbegrenzer nur als Tabelle, Hinterachshilfe symmetrisch, Upgrades, Drift- und Dragmodus fehlen.
- Kamera: gleitender Mittelwert 0x48ec00 und Bodenabstand 0x483b90 fehlen, Glättung vermutet.
- Rennen: Drag, Drift, Knockout, Zeitrennen, Aufholhilfe und Bestzeitvergleich fehlen. Alle Menümodi starten ein normales Rennen auf der gewählten Strecke. Rücksetzzonen auf 1102/1107 liegen teils auf der Route; Zonentypen 4, 5, 8, 9 und mehrere TrackInfo-Felder offen.
- Kollision: Flag 1, Flag 8 und Oberflächenbyte +2 ohne Bedeutung; unter 1168 von 1311 Routenknoten liegt Boden.

**Eingabe und Oberfläche**
- DirectInput 8 fehlt (Lenkrad, Pad). Escape schließt das Fenster statt Pause; im Menü ist Zurück die Rücktaste.
- Kein HUD im Bild (Anzeige im Fenstertitel), keine Pause, kein Ergebnisbildschirm.
- Frontend: Beschreibungszeile leer (MsgR-Arten 1, 0x301, 0x501), Streckenwahl ohne Karte, Länge und Bestzeit, Auto- und Optionsmenüs fehlen, kein Kerning, Navigation räumlich nachgebaut.

**Grafik**
- Kein echtes Streaming: alle Blöcke einer Strecke werden beim Laden gelesen. Zuschauer ohne Knochenanimation, Straßenspiegelung und Scheinwerfer fehlen, Licht fest statt Kugelflächenfunktionen. Strecke 1001 vermisst 3 Texturen, 1201 60.
- Auto: echte Haut `<AUTO>_SKIN1` (Vinyls, Abziehbilder) fehlt, Lack ist eine Näherung; Bremsscheiben, Lichtschein und Schatten fehlen; Räder drehen und lenken nicht; Felgen aus Cars/WHEELS nicht auf den Radradius skaliert.
- `STREAML1RX.BUN` (Strecke 1099) lädt nicht (TRN_GUARDRAIL_01, solid.cpp read_mesh).
- `nfsu_validate` zeichnet Strecken noch über die alte `City`-Schnittstelle ohne Streckendaten.

**Ton**
- Nicht angehört. Motor ist eine Schleife mit Tonhöhe statt der vier Stimmketten, keine Liedtitel, keine Lautstärkeregler, Strom-Suche läuft vom Anfang der Datei.
