# Index der Dokumentation

Dokumentation von re-nfsu, einer inoffiziellen Fan-Engine für Need for Speed Underground.

Eine Zeile je Datei. Ein Thema je Datei, keine Datei über 300 Zeilen. Neue Dateien hier eintragen, Altes mit Verlaufscharakter nach `archiv/`.

## Überblick

| Datei | Inhalt |
|---|---|
| [manual.md](manual.md) | Manual: requirements, install, launcher, modes, window and settings (English) |
| [building.md](building.md) | Building on Windows, macOS, Linux, checks, layout, tools (English) |
| [testing.md](testing.md) | What testers can play and what to look at (English) |
| [architecture.md](architecture.md) | Programme, Schichten, Datenfluss, Hauptschleife, Tabellen aus der Exe, Prüfungen (englisch) |
| [xp-build.md](xp-build.md) | Ziel, Quellen, Technik, Aufbau, Optionen von `nfsu.exe`, XP-Prüfung, offene Punkte |
| [guide/](guide/README.md) | Guide to the original game: all career races, prices, unlocks, style rewards, magazines, tracks, tips from the walkthroughs (English) |
| [durchspielen.md](durchspielen.md) | Autopilot: Aufruf, Ablauf, Hilfen, Stand, Messfahrten |
| [progress.md](progress.md) | Funktionsliste mit Teststand (erzeugt von `tools/progress.py`) |
| [differences.md](differences.md) | Known differences from the original, deliberate changes and open questions |
| [launcher.md](launcher.md) | Launcher: controls, files, switches for runs without a mouse |
| [installer.md](installer.md) | Setup: Ablauf, Pflichtdateien, Testschalter |
| [macos.md](macos.md) | Nativer macOS-Build: Plattformschicht, Grenzen |
| [render-backends.md](render-backends.md) | The renderer: interface, Direct3D 9 and OpenGL backend, how to add one |
| [enhanced-look.md](enhanced-look.md) | The optional better looking picture: what it changes, what it costs |
| [console-gamma.md](console-gamma.md) | The optional darker picture of the Xbox 360: curve, source, checks |
| [linux.md](linux.md) | Nativer Linux-Build: Bauskript, Voraussetzungen, offene Punkte (englisch) |

## Rennen, Fahren, Karriere

| Datei | Inhalt |
|---|---|
| [race/rennablauf.md](race/rennablauf.md) | Rennzustände, Start, Lap Knock Out, Tests |
| [race/streckendaten.md](race/streckendaten.md) | Formate: Route, Zonen, Marker, Streckenliste, Karriere-Events |
| [race/ki-rennen.md](race/ki-rennen.md) | KI-Fahrer über ganze Rennen |
| [race/same-on-all-platforms.md](race/same-on-all-platforms.md) | Races run bit for bit the same on Windows and macOS: cause, rules, tests |
| [race/zeitfahrten.md](race/zeitfahrten.md) | Zeitfahrten, Zeitlimits, Prüffahrer |
| [race/records.md](race/records.md) | Best times per track: rules of the original, profile, track selection |
| [race/split-screen.md](race/split-screen.md) | Two players on one screen: menu path, controls, rules of the original and our own |
| [race/karriere.md](race/karriere.md) | Go Underground: Schichten, Regeln, Freischaltungen, Spielstand, Abweichungen |
| [drift/ablauf-und-multiplikator.md](drift/ablauf-und-multiplikator.md) | Drift-Wertung: Eingänge, Intensität, Multiplikator, Bonusbelag |
| [drift/punkte-rennablauf-hud.md](drift/punkte-rennablauf-hud.md) | Drift-Wertung: Punkte, Rennablauf, Drift-HUD, Tabellen |
| [module-drag.md](module-drag.md) | Drag-Rennen: Schalten, Motorhitze, Gegner, HUD |
| [module-train.md](module-train.md) | The train on 14th and Vine Construction: where, when and how it drives, contact, opponents, sound |
| [module-plane.md](module-plane.md) | The plane that takes off at Terminal (1004): start, flight, sound |
| [module-free-run.md](module-free-run.md) | Free run of the quick race, street rules of the traffic |
| [module-traffic.md](module-traffic.md) | Verkehr: Daten in TRACKB, Verhalten, Treffer |
| [module-dynamics.md](module-dynamics.md) | Fahrphysik nach dem PhysicsMover, Beläge, Messwerte |
| [module-street-props.md](module-street-props.md) | Signs, bins and barriers a car can knock over: data, physics, setting |
| [module-vehicle.md](module-vehicle.md) | Fahrzeugdaten aus GLOBALB, Tastatur, Verfolgerkamera |
| [module-collision.md](module-collision.md) | Streckenkollision aus TRACKB |
| [module-camera.md](module-camera.md) | Kameras im Rennen |

## Oberfläche

| Datei | Inhalt |
|---|---|
| [frontend/pakete-und-formate.md](frontend/pakete-und-formate.md) | FEng-Pakete (`.fng`), Schriften, Sprachtexte, Dateien des Frontends |
| [frontend/karriere-bildschirme.md](frontend/karriere-bildschirme.md) | RACE MAP, Willkommenstext, Prolog und erstes Auto, Statistik, Rangliste, Abspann |
| [frontend/reward-screens.md](frontend/reward-screens.md) | Unique parts from TJ and Samantha, reward screens, order of reward, movie and magazine, garage movie |
| [frontend/quick-race.md](frontend/quick-race.md) | Quick race: track selection, race options, mode locks, several tracks in a row |
| [frontend/loading-screen.md](frontend/loading-screen.md) | Loading screen: when it shows, the bar, which tip comes when |
| [frontend/autowahl.md](frontend/autowahl.md) | Autowahl und Tuning |
| [frontend/hintergrundszene.md](frontend/hintergrundszene.md) | 3D-Hintergrundszene des Menüs |
| [frontend/spielerprofile.md](frontend/spielerprofile.md) | Spielerprofile, Namenseingabe, Speichern |
| [frontend/mouse.md](frontend/mouse.md) | Mouse in the menus: pointer, hit test, bar with BACK and NEXT |
| [frontend/optionen-und-pause.md](frontend/optionen-und-pause.md) | Optionen, Hauptmenü, Tastenbelegung, Pausemenü, Ergebnis |
| [module-garage.md](module-garage.md) | Optisches Tuning, Lack, Vinyls, Aufkleber, Style-Punkte, Rufsterne |
| [module-hud.md](module-hud.md) | Rennanzeige: Drehzahlmesser, Zeiten, Countdown, Minimap |
| [module-input.md](module-input.md) | Vibration and force feedback: events, strengths, devices |
| [module-menu.md](module-menu.md) | Internes Menü im laufenden Spiel |
| [module-movies.md](module-movies.md) | MAD-Filme: Format, Wiedergabe, welche wann laufen |

## Grafik, Ton, Netz, Prüfung

| Datei | Inhalt |
|---|---|
| [module-world_render.md](module-world_render.md) | Stadt: Shader, nasse Straße, Scheinwerfer, Lampen, Himmel |
| [module-crowd.md](module-crowd.md) | Scenes before the countdown and after the race: people, camera and cars, skeletons, clips, light |
| [module-car_render.md](module-car_render.md) | Auto-Darstellung nach `car.efx` |
| [module-car_visual.md](module-car_visual.md) | Auto aus der Teile-Datenbank, Texturen, Aufkleber, Lack |
| [module-effects.md](module-effects.md) | Unschärfe, Partikel, Lichtschein |
| [module-audio.md](module-audio.md) | DirectSound, Formate, EA Trax, Fahr- und Menügeräusche |
| [module-net.md](module-net.md) | Games over the network (who computes what, protocol, protection) and the lobby server |
| [module-validation.md](module-validation.md) | `nfsu_validate`: Massenprüfung und Offscreen-Bilder |

## Archiv

| Datei | Inhalt |
|---|---|
| [archiv/xp-build-runden-2026-11.md](archiv/xp-build-runden-2026-11.md) | Meilensteinplan und Verlauf der Runden 1 und 2 (30.11.2026) |
| [archiv/uebergabe-2026-12.md](archiv/uebergabe-2026-12.md) | Übergaben und Entscheidungen vom 30.11. bis 07.12.2026 |
