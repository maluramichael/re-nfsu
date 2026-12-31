# Modul Drag-Rennen (game/drag_*, hud/hud_drag)

Nachbau des Dragrennens von Speed.exe. Aufruf `nfsu.exe -mode race -event drag -track 1201` (Strecken 1201, 1202, 1206,
1207, 1210, 1214) oder aus dem Menü.

Bedienung: Pfeil links und rechts wählen die Spur (kurz antippen: eine Spur, halten: weiter), A / Einfg schaltet hoch,
Z / Entf runter, Gas, Bremse und Nitro wie sonst. Gelenkt wird nicht.

## Parts

| File | Sections |
|---|---|
| [module-drag/specification.md](module-drag/specification.md) | Spezifikation |

## Stand des Nachbaus

| Datei | Inhalt |
|---|---|
| `engine/physics/drag_shift.{h,cpp}` | Regeln ohne Zustand: Schaltfenster, Schaltgüte, Meldung, Schaltlicht, Motorhitze, Schub |
| `engine/physics/vehicle.{h,cpp}` | Startlinie, Bewertung beim Hochschalten, Schub, Hitze im Antrieb (nur `DriveMode::Drag`; the start line works in every race mode) |
| `engine/game/drag_lanes.{h,cpp}` | Fahrspuren aus dem Straßennetz der Strecke (Chunk 0x34121) |
| `engine/game/drag_race.{h,cpp}` | Startaufstellung, Spurwahl, Gegner, Ausscheiden, Zähler für HUD und Ergebnis |
| `engine/game/drag_path.{h,cpp}` | search for the way of an opponent: walls, traffic, rivals, over several lane changes |
| `engine/game/traffic_forecast.cpp` | where a traffic car will be in the next seconds, also on its way across the road |
| `engine/assets/drag_camera_keys.{h,cpp}`, `engine/scene/drag_camera.{h,cpp}` | cameras of the track (chunk 0x3b200), an option |
| `engine/scene/car_damage.{h,cpp}`, `car_windows.{h,cpp}`, `app/race_damage.cpp` | broken parts of a totaled car, the option "Damage" |
| `engine/hud/hud_drag.cpp` | Schaltlicht, Schaltmeldung, Motorhitze, Nadel über `drag_HUD_test.fng`, track line (an option) |
| `app/race_mode.cpp` | Handschaltung und HUD-Werte |
| `engine/frontend/race_results.cpp`, `post_race_screens.cpp` | Rangliste, danach Statistik (`PostRaceStats.fng`) |

Tests: `tests/test_drag.cpp` (`drag_shift_rules`, `drag_launch`, `drag_manual_shift`, `drag_engine_blows`),
`tests/test_drag_race.cpp` (`drag_setup`, `drag_lane_change`, `drag_player_race`, `drag_ai_race`, `drag_ai_setups`,
`drag_career_pilot`, `drag_pilot_stock_car`, `drag_event_pedal_limit`, `drag_way_around_obstacles`), `tests/test_traffic_race.cpp` (`traffic_drag_race`,
`traffic_drag_crossing`), `tests/test_drag_camera.cpp`, `tests/test_drag_hud.cpp` (`drag_hud_model`, `drag_track_line`,
`drag_track_line_cars`), `tests/test_pause_results.cpp` (`pause_menu_drag_cameras`,
`pause_menu_drag_damage`), `tests/test_car_damage.cpp`.

## Abweichungen und eigene Regeln

- **Schaltfenster W** ist die Tabelle 0x6fff60 (Karte 3524, vier Leistungsklassen zu neun Gängen). Sie steht einmal
  in `drag::shift_window` (`physics/drag_shift.cpp`); Bewertung, Schaltlicht des Drags und Schaltlicht der übrigen
  Rennen (`hud/hud_formulas.cpp`) nehmen sie von dort. Vorher rechnete der Drag mit einer Näherung.
- **Spurfolger:** Lenkung auf einen Punkt der Spur voraus mit Gierdämpfung und Sockel gegen die Totzone der Lenkung.
- **Spuren** werden alle auf die Rennroute projiziert statt dem Pfad des Autos entlang gesucht. Ob ein Wechsel erlaubt
  ist, entscheidet ein Strahltest gegen die Wände statt der Verbotstabelle 0x6ee1e8 (Strecken 1206, 1214).
- **Opponents** search a way ahead over all lanes: walls, traffic where it will be when they get there, and rivals. A
  change of lane has a cost, and a rival beside them counts as staying in the lane, so nobody pushes. Without a gap they
  brake. Street props are a cost in the same grid: no crash, but the drivers go around them where that is cheaper
  ([module-street-props.md](module-street-props.md#the-test-driver)).
- **Gegner** halten an der Linie die Anfahrdrehzahl, gestreut wie ihre Schaltpunkte. Unter 8 m/s geben sie im
  Schnellrennen Vollgas (mit 0.93 und Kupplungsfaktor 0.4 würgen GOLF und CIVIC ab), in der Karriere gilt die Gasgrenze
  des Events wie im Original ab dem Start. Im höchsten Gang bleiben sie knapp unter der Redline, sonst
  gehen auf der Meile die Motoren kaputt. Hängende Gegner werden wie im Straßenrennen zurückgesetzt.
- **Nadel:** Bogen von -45 bis +45 Grad um den Drehpunkt, an den Zifferblättern abgemessen. Die Wahl der Bilder
  `3RDPERSONDRAG_*` nach den Schwellen des runden Tachos ist gefolgert, ebenso die Farben des Schaltlichts.
- **HUD:** nur die nachgebauten Teile sind sichtbar.
- **Drag cameras** are an option, off as in the original: `drag_cameras` in `nfsu.ini`, the launcher, or "Drag Cameras" in
  the pause menu of a drag race. Left out because no key uses it: tangents between two camera keys (0x480310) and the
  check against walls (+7).
- **Track line** is an option, off as in the original: `drag_track_line`. Place, the plain thin line and the markers are
  our own: the player left of it, the others right of it, by their progress from start to finish.
- **Broken lamps go dark** (`drag_dark_lamps`): own addition, off by default. The lamps of a totaled car glow on in the
  original ([module-effects.md](module-effects.md)).
- **Damage** (`drag_damage`): the pause menu keeps Shift Assist and Stability Control above the row, the original has only
  "Damage" there. That it is on by default is a guess, the start value was not found.
- **Hitze** bleibt über ein Zurücksetzen erhalten (im Spiel offen). Beim Zurücksetzen kommt das Auto auf seine Spur.
- **Karriere:** Jeder Gegner fährt mit seinem Können aus dem Event (Schaltversätze, Nitro-Wartezeit). Wer mit Motor-
  oder Totalschaden ausscheidet, ist nicht im Ziel und hat die Etappe verloren.
- **Countdown:** Zusätzlich zur Startlinie hält die Fahrphysik jedes Auto über den Impuls (PhysicsMover 0x477e09,
  `module-dynamics.md`).

## Reliability of the opponents

Measured on 27.12.2026 without a picture: 432 runs, six tracks, no and medium traffic, three sets of cars, three
difficulties, career and three quick race grids, the player's car driven by the AI too. In one run a car was lost (1201
with traffic). No blown engine, no car stuck. Before the search for a way it was about 30 of 432. Causes: a thin post on 1214 at 843 m, ramps and a barrier at 880 to 1120 m, and cars that pushed each other sideways.

More seeds find a few more losses, all with traffic or cars side by side: 3 in 288 runs and 5 in 360.

The runs react to the precision of the maths: Direct3D sets the FPU to 24 bit (`gfx/device.cpp`). The drag cases set it
themselves, so that they do not depend on the order of the tests. `drag_ai_race` wants all four cars home on every track.

Tried and dropped: a line around the obstacles, computed while loading (commit 7e8f799).

## Offen

- Auf dem XP-Testrechner und gegen das Original ungeprüft: Zeiten, Spielgefühl des Spurwechsels, ob Motoren im höchsten
  Gang auch im Original so heiß werden. Von Hand gefahren ist noch niemand.
