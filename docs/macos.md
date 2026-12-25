# macOS-Build (nativ, SDL2 und OpenGL)

Stand 15.12.2026. Die Engine baut auf macOS nativ mit clang (Apple Silicon, arm64), ohne Wine oder eine andere Kompatibilitätsschicht. Der Windows-Pfad (XP, Direct3D 9, DirectSound, Win32) bleibt unverändert; jede Plattform hat genau eine Umsetzung der Plattformteile, CMake wählt sie nach Dateinamen (`_win32`, `_dsound` gegen `_posix`, `_sdl`).

## Bauen und starten

```
brew install cmake sdl2
sh tools/build-mac.sh -t        # baut nach .local/build-mac und lässt nfsu_test laufen
.local/build-mac/app/nfsu -data ~/Games/nfsu
```

Das erste Konfigurieren lädt anvil (gemeinsamer Code, fester Tag in `CMakeLists.txt`) von GitHub und braucht Netz. Gegen einen lokalen Checkout: `ANVIL_DIR=<pfad> sh tools/build-mac.sh`.

Spielordner: Kopie der eigenen Installation (Ordner mit `GameData/`), außerhalb des Repos, zum Beispiel per rsync nach `~/Games/nfsu`. Programm und Spieldaten liegen getrennt; `-data` zeigt auf den Ordner. Zum Doppelklicken gibt es `NFSU.app` (nächster Abschnitt). Eine Kopie von `nfsu` im Spielordner (`cp .local/build-mac/app/nfsu ~/Games/nfsu/`) nimmt ohne `-data` den eigenen Ordner; das SDL2 kommt aus Homebrew. Test ohne Fenster im Vordergrund und ohne Ton: `-background -mute` (Umgebung `NFSU_BACKGROUND=1`, `SDL_AUDIODRIVER=dummy`).

## App bundle

`sh tools/build-mac.sh -a` builds `NFSU.app` and installs it to `/Applications`; `tools/make-app-mac.sh` alone packs an existing build to `.local/NFSU.app`. A double click opens the main menu, like `nfsu` without arguments. All switches work on the command line: `/Applications/NFSU.app/Contents/MacOS/nfsu -track 1001`.

- **Game data stays outside of the app.** It looks for `Global/GLOBALB.BUN` in the folder that contains `NFSU.app`, otherwise it uses `~/Games/nfsu`. `-data <folder>` overrides the data folder.
- **Settings, profiles, saves and the log** go to that same folder, never into the bundle: writing there would break the signature, and an update would delete them. The app and `~/Games/nfsu/nfsu` therefore share profiles. The rule is `program_directory()` in `engine/core/file.h`, test `app_bundle_directories`.
- **SDL** is in `Contents/Frameworks`. SDL2 from Homebrew is sdl2-compat, which loads SDL3 from the folder it is in, so both are copied. The script removes every search path into Homebrew and stops if one is left.
- **Icon:** `app/macos/nfsu.icns`, drawn by `tools/make-icon-mac.sh` from `app/macos/icon.svg`: the motif of the Windows icon, nothing from the game.
- **Signature:** ad hoc, which is enough on the Mac that built it. `CODESIGN_IDENTITY="Developer ID Application: ..."` signs with a certificate (not tried). There is no notarization.
- **Not a download yet:** the Homebrew libraries need the macOS version they were built for, and the script writes that version into `LSMinimumSystemVersion`. An app for other Macs needs its own SDL build with an older target.

## Aufbau der Plattformschicht

| Teil | Windows | macOS |
|---|---|---|
| Fenster, Eingabe | `platform/window_win32.cpp` | `platform/window_sdl.cpp` (SDL2, OpenGL-Kontext) |
| Tastencodes | Virtual-Keys | `os.h` nimmt die Werte aus anvil (`re::sdl::vk_from_key`) |
| Ton | `audio/device_dsound.cpp` | `audio/device_sdl.cpp` (anvil `re::sdl::AudioOutput`) |
| Joystick | `platform/joystick_win32.cpp` | `platform/joystick_sdl.cpp` |
| Dateien, Dateiabbild, Sperre | Win32 | POSIX (`file_posix.cpp`, `mapped_file_posix.cpp`) |
| Fehlerfenster | `platform/error_box_win32.cpp` | `platform/error_box_sdl.cpp` |
| Videoaufnahme | `re::VideoRecorder` aus anvil (CreateProcess) | `re::VideoRecorder` aus anvil (popen, ffmpeg per Pipe) |
| Text of the internal menu and the autopilot display | `platform/text_bitmap_win32.cpp` (GDI) | `platform/text_bitmap_mac.cpp` (Core Text) |
| Grafik | Direct3D 9 | `engine/gfx_gl/`: dieselbe Teilmenge von Direct3D 9 über OpenGL 4.1 Core |

Gemeinsamer Code kennt nur `platform/os.h`, `platform/window.h`, `core/file.h` und die Direct3D-9-Schnittstelle.

## Grafik: Direct3D-9-Teilmenge über OpenGL

Die Engine zeichnet ausschließlich über `IDirect3DDevice9` (Festfunktion plus Shader 2.0). Auf macOS gibt es dafür kein Direct3D und keinen anvil-Renderer, der GL-Shader kann (die anvil-Fensterschicht arbeitet mit `SDL_Renderer`). Deshalb liefert `engine/gfx_gl/d3d9_shim/d3d9.h` genau die benutzte Teilmenge der Schnittstelle (Geräte, Texturen, Puffer, Deklarationen, Shader, Zustandsblöcke, Abfragen) und `gl_device.cpp` setzt sie auf OpenGL 4.1 Core um. Das ist dasselbe Muster wie bei `os.h`: Windows-förmige Schnittstelle, Spielcode unverändert. Es ist eine plattformeigene Grafikschnittstelle der Engine, keine Übersetzungsschicht für fremde Programme.

- Das Bild wird in D3D-Ausrichtung (Zeile 0 oben) in einen eigenen Bildpuffer gezeichnet, `Present` kopiert es gespiegelt ins Fenster. Der Vertexshader bildet den Clipraum von D3D (z von 0 bis w) auf den von GL ab und setzt den Halbpixelversatz.
- Die Shader aus `shaders/*.hlsl` sind von Hand nach GLSL 4.10 portiert (`shaders/gl/`), die Registernummern bleiben (`vc[]`, `pc[]`). `tools/embed-glsl.cmake` bettet sie unter denselben Namen ein wie fxc den Bytecode.
- Die Festfunktion (Beleuchtung, Textur-Stufe 0, Nebel, Alphatest) übernimmt ein Ubershader.
- Texturen: A8R8G8B8, X8R8G8B8, DXT1, DXT3, DXT5 (S3TC), Rendertexturen und Cubemaps. Abfragen (Occlusion) laufen über `GL_SAMPLES_PASSED`.
- Mit `NFSU_GL_DEBUG=1` prüft `gl_check` nach jedem Aufruf auf GL-Fehler.
- `SetRenderTarget` sets viewport and scissor rectangle to the whole new target, as Direct3D 9 does. Without it the half size passes of the speed blur draw one quadrant and the composite lays it, twice as large, over the picture (test `gfx_render_target_sets_viewport`, which runs against real Direct3D 9 on Windows).

Gelernt: Eine Tiefenfläche als `DEPTH_STENCIL_ATTACHMENT` anhängen und danach `DEPTH_ATTACHMENT` auf 0 setzen löst die Tiefe wieder. Tiefe und Schablone getrennt anhängen.

## Eigenheiten

- Alle Größen sind echte Pixel; auf Retina ist das Fenster in Punkten halb so groß.
- Exklusives Vollbild gibt es nicht (`EnumAdapterModes` liefert keine Modi), die Anzeige fällt auf randlos zurück.
- Internal menu and autopilot display draw their text through `TextBitmap` (`engine/platform/text_bitmap.h`), with the fonts that both systems ship (Arial, Tahoma). The Mac places glyphs by the rules of GDI (whole pixels, rounded advances, no kerning), so widths and positions are the ones of Windows; only the anti-aliasing of the strokes differs. Test `text_bitmap`.
- clang läuft mit `-ffp-contract=off`, damit die Gleitkommarechnung nicht durch Fused-Multiply-Add abweicht. Der x87-24-Bit-Modus des Windows-Tests (`Fpu24`) entfällt auf arm64.
- Races run bit for bit as on Windows, because the simulation takes its angle functions from `engine/core/sim_math.h` (`docs/race/same-on-all-platforms.md`).
- `long` ist unter macOS 8 Byte breit; Formate nutzen feste Breiten.

## Belegt

Native Läufe im Hintergrund mit echten Spieldaten: Hauptmenü, Autoviewer, Strecke, Rennen mit Gegnern, HUD, nasser Straße, Spiegelung und Autolack (Bilder in der Prüfseite zu Karte 3328). `nfsu_test` ohne die Win32-Tests (`display`, `game_folder`, `launcher`, `mem_limit`, `validate_scenarios`).

## Offen

- Gegenprobe der Änderungen am gemeinsamen Code auf Windows.

## Checks before a push

On macOS `.githooks/pre-push` runs `tools/check.sh` in place of `tools/check.ps1`: clang-format over all files, clang-tidy with the rules of `.clang-tidy` over the changed `.cpp`, a build with AddressSanitizer and its tests without game data, then `tools/sauber.py --gate`. Findings in code that Windows never compiles are counted in `.sauber-basis-posix.json` (`uv run --no-project python -I tools/sauber.py --only tidy --update` writes it). The tools come through `uvx` in fixed versions. `sh tools/check.sh --fix` formats, `--all` lints every file. A tree that passed is not checked twice.

Only Windows and the CI check for leaks, 32 bit and the files that only the Windows build compiles. clang-tidy is 19.1.0.1 here and 19.1.5 in the CI, and a few checks that misfire on macOS are off (`TIDY_OFF` in the script), so the CI can still find something.

## Launcher

`re-nfsu-launcher` is built too, its window comes from SDL. It finds the game in its own folder or in `~/Games/nfsu`.
