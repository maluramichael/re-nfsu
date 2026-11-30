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
- Eingabe: zuerst Win32-Tastaturnachrichten, später DirectInput 8 für Lenkräder und Pads.
- Ton: DirectSound (ab Meilenstein 5).
- Keine Abhängigkeit, die XP nicht hat (keine neueren CRT-DLLs, keine API ab Vista). Prüfen mit `dumpbin /imports`.
- Spieldaten: Pfad per Kommandozeile oder das Verzeichnis der Exe. Lokale Teilkopie zum Entwickeln in `.local/game/`.

### Aufbau

Abhängigkeiten nur von oben nach unten: `app` → `gfx`, `platform` → `assets` → `core`. `assets` kennt kein D3D, `gfx` kennt keine Dateiformate.

| Ort | Inhalt |
|---|---|
| `engine/core/` | `bytes.h` (ByteView, ausrichtungsfreies Lesen), `hash.h` (`string_hash` = bStringHash), `file`, `log`, `math.h` (Vec3, Mat4 wie D3D) |
| `engine/assets/` | `chunk` (Chunk-Baum, prüft lückenlose Kachelung), `jdlz`, `texture_pack` (TPK inkl. JDLZ-Ströme und P8-Paletten), `solid` (Modelle), `chunk_ids.h` |
| `engine/platform/` | `window` (Win32-Fenster, Nachrichten, Tasten) |
| `engine/gfx/` | `device` (D3D9, Geräteverlust), `texture_cache` (Hash → Textur, weiße Ersatztextur), `model` (VB/IB je Solid) |
| `app/main.cpp` | nfsu.exe: Optionen `-data`, `-car`, `-quit <s>`, Hauptschleife |
| `tests/test_assets.cpp` | nfsu_test.exe: Leser gegen echte Dateien und die Zahlen aus Caliko06 (112 Texturen, 399 Solids beim RX7) |

Befund beim Test: Namensfelder sind abgeschnitten (Texturen 0x18, Solids 0x1c Byte), der gespeicherte Hash gilt für den vollen Namen. Deshalb sucht die Engine nur über Hashes.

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

## Stand

| Nr | Stand |
|---|---|
| 1 | erledigt (30.11.2026): Test besteht auf Build-Rechner, nfsu.exe läuft auf XP-Testrechner (GeForce 7800 GTX, `tools/run-XP-Testrechner.ps1`) und zeigt das RX7 (13 Serienteile KIT00, LOD A, 112 Texturen), Screenshot `nfsu-20261130-153153.png`. Karosserie weiß: `RX7_SKIN1` steht in keinem Paket, das Spiel setzt es zur Laufzeit aus Lack, Türlinie und Vinyl zusammen (car_assets.md Abschnitt 5, offen). Räder fehlen noch (Positionen aus den Markern 0x13401a) |
| 2 | nächster Schritt: `Tracks/STREAML1RA.BUN` (rund 92 MB) holen, Sektionen 0x80034100 lesen (Kopf 0x34101, Modellslots 0x34102, Platzierungen 0x34103, track.md und assets.md), Weltmodelle haben 24-Byte-Vertices (car_draw_census.txt), freie Kamera |
