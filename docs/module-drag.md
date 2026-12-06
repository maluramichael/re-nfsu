# Modul Drag-Rennen (game/drag_*, hud/hud_drag)

Nachbau des Dragrennens von Speed.exe. Aufruf `nfsu.exe -mode race -event drag -track 1201` (Strecken 1201, 1202, 1206,
1207, 1210, 1214) oder aus dem Menü.

| Datei | Inhalt |
|---|---|
| `engine/game/drag_shift.{h,cpp}` | Regeln ohne Zustand: Schaltfenster, Schaltgüte, Meldung, Schaltlicht, Motorhitze, Schub |
| `engine/physics/vehicle.{h,cpp}` | Startlinie, Bewertung beim Hochschalten, Schub, Hitze im Antrieb (nur `DriveMode::Drag`) |
| `engine/game/drag_lanes.{h,cpp}` | Fahrspuren aus dem Straßennetz der Strecke (Chunk 0x34121) |
| `engine/game/drag_race.{h,cpp}` | Startaufstellung, Spurwahl, Gegner, Ausscheiden, Zähler für HUD und Ergebnis |
| `engine/hud/hud_drag.cpp` | Schaltlicht, Schaltmeldung, Motorhitze, Nadel über `drag_HUD_test.fng` |
| `app/race_mode.cpp` | Handschaltung, HUD-Werte, Rangliste und Statistik (`PostRaceStats.fng`) |
| `tests/test_drag.cpp`, `test_drag_race.cpp`, `test_drag_hud.cpp` | `drag_shift_rules`, `drag_launch`, `drag_manual_shift`, `drag_engine_blows`, `drag_setup`, `drag_lane_change`, `drag_player_race`, `drag_ai_race`, `drag_hud_model` |

Bedienung: Pfeil links und rechts wählen die Spur (kurz antippen: eine Spur, halten: weiter), A / Einfg schaltet hoch,
Z / Entf runter, Gas, Bremse und Nitro wie sonst. Gelenkt wird nicht.

## Herkunft

Ghidra-Dekompilat des Caliko06-Klons (Commit `78f6fc3`, `census/ghidra/decomp_*.c`, `census/names.tsv`,
`docs/re/race_setup.md`, `docs/re/rivals.md`, `docs/re/traffic.md`), nachgelesen am Speicherabbild der eigenen
Installation. Kein Code übernommen. Markierung: **V** am Maschinencode oder an den Daten geprüft, **I** gefolgert.

## Antrieb

- **Handschaltung** (V 0x4b56ac, 0x461e70, 0x461f40): Im Drag fährt der Mensch immer mit Handschaltung. Hoch und runter
  ändern den Gangwunsch um eins; aus N führt "runter" nicht in R.
- **Startlinie** (V 0x4607f0, 0x4616b4, 0x461510): Bis Grün stehen Leerlauf und Bremse 1, das Gas ist frei. Bei Grün
  legt das Spiel den ersten Gang ein. Das ist ein Hochschalten und wird bewertet: die Startdrehzahl zählt gegen die
  Anfahrdrehzahl `up_rpm[1]`. Ein Frühstart ist damit nicht möglich.
- **Schaltgüte** (V 0x46e940), bei jedem Hochschalten, auch der Gegner (0x46e72c), mit u = Hochschaltdrehzahl und
  W = Fenster:

  | Drehzahl | Güte | Meldung (V 0x4a4a50) |
  |---|---|---|
  | u bis u + 0.05 W | 1.0 | Perfect Shift! |
  | u - 0.475 W bis u | 0.85 | Perfect Shift! |
  | u - 0.95 W bis u - 0.475 W | 0.5 | Good Shift! |
  | darunter | 0 | Short Shift! |
  | ab u + 0.05 W | -1 | Over Rev! |

- **Fensterfaktor** (V 0x476d97): Mensch im Schnellrennen 3.0 / 1.5 / 1.0 je Schwierigkeit, in der Karriere 1.0.
  Gegner: Kupplungsfaktor 0.4 / 0.8 / 1.0 (V 0x476dcc).
- **Wirkung** (V 0x46dfa0, 0x46dc98, 0x46df05, 0x479640): gute Güte kuppelt schneller, gibt mehr Griff und einen
  Gasfaktor `1 + (0.5 - t) / 0.5 * q * 2`. t läuft ab dem Schaltwunsch (der erste Schritt mit geschlossener Kupplung
  setzt die Uhr), nicht erst ab dem Einkuppeln. Güte -1 kuppelt ab dem zweiten Gang mit Faktor 0.35.
- **Motorhitze** (V 0x46ca90, 0x46cff0): ab der Redline +0.35 je s, darunter -0.1 je s, vor Grün und im ersten Gang mit
  gutem Start steht sie. Über 0.7 sinkt das Moment auf `(1 - (h - 0.7) / 0.3) / 1.1`, bei 0.95 länger als 1 s ist der
  Motor kaputt.
- **Gegner** (V 0x476e02, 0x46d700): zufällige Schaltpunkte aus RacerAITuning je Können, Grenze ist der Begrenzer.

## Rennen

- **Startplätze** (V 0x4b55b0, 0x4b4610, 0x4b6300): vier Plätze nebeneinander (Marker 0..3), Spieler auf Platz 4,
  Gegner 1..3; im Schnellrennen tauscht der Spieler mit einem zufälligen Teilnehmer, in der Karriere steht er auf
  Platz 1.
- **Ziel** (F): Marker `ForwardFinishLine`, 1609 bis 1684 m hinter der Startlinie, eine Runde (V 0x434270).
- **Spuren** (V 0x456e90, F): Straßennetz 0x34121, Sektionskopf 0x27c (+0x270 sechs Schalter je Seite), Knoten 0x88
  Byte (+0xc / +0x14 Richtung je Seite, +0x52 / +0x5e Querablagen s16 in 1/256 m entlang (dy, -dx)). Auf allen sechs
  Strecken fallen die vier Startplätze genau auf vier dieser Spuren.
- **Spurwahl** (V 0x4605e0, 0x45d800, 0x45d970, 0x45d920): erst ab 2 m/s. Solange die Taste gedrückt ist, zielt das Auto
  auf die fernste erreichbare Spur der Richtung; losgelassen auf die nächste Spur jenseits der Ausgangsspur.
- **Ausscheiden** (V 0x43577c, 0x465d9c): Motorschaden ("Blown Engine") oder ein Stoß ab 35 ("Totaled!", Hitze 1.5)
  geben den letzten freien Platz. Das gilt für jedes Auto, auch für Gegner.
- **Ergebnis** (V 0x49cc70, 0x433d45): Rangliste (`PostRaceResults.fng`), mit Enter die Statistik
  (`PostRaceStats.fng`): Zielzeit, Rückstand, Höchsttempo, perfekte Schaltungen und ihr Anteil. Perfekt heißt Güte
  über 0.5. Links und rechts blättern durch die Fahrer.

## Abweichungen und eigene Regeln

- **Schaltfenster W ist eine eigene Näherung.** Das Spiel liest W aus der Exe-Tabelle 0x6fff60 (Leistungsklasse mal
  Gang, mehr als 16 Werte, nicht ohne Freigabe einchecken). Hier: `u * 0.1 * (1 + Klasse / 3) / Gang`. Die echte Tabelle
  gehört in `drag::shift_window` (`game/drag_shift.cpp`), Bewertung, Schaltlicht und HUD nehmen sie von dort. Hinweis:
  Das Schaltlicht der Straßenrennen benutzt die Tabelle schon seit früher (`hud/hud_formulas.cpp`).
- **Spurfolger:** Lenkung auf einen Punkt der Spur voraus mit Gierdämpfung und Sockel gegen die Totzone der Lenkung.
  Das Spiel hat dafür den DragController auf dem Straßennetz.
- **Spuren** werden nicht dem Pfad des Autos entlang gesucht, sondern alle auf die Rennroute projiziert. Ob ein Wechsel
  erlaubt ist, entscheidet ein Strahltest gegen die Wände statt der Verbotstabelle 0x6ee1e8 (Strecken 1206, 1214).
- **Gegner:** weichen Wänden und Autos aus, indem sie die Spur mit der längsten freien Fahrt nehmen, und bremsen ohne
  Lücke. An der Linie halten sie die Anfahrdrehzahl, gestreut wie ihre Schaltpunkte. Gas höchstens 0.93 / 0.97 / 1.0
  (V 0x6b7c20), ab Hitze 0.7 kein Gas und kein Nitro (V 0x45ffb0). Zusätzlich bleiben sie im höchsten Gang knapp unter
  der Redline: bei uns fällt die Drehzahl nach dem Gaswegnehmen auf der Meile zu langsam, die Motoren gingen kaputt.
- **Nadel:** Bogen von -45 bis +45 Grad um den Drehpunkt, an den Zifferblättern abgemessen. Die Wahl der Bilder
  `3RDPERSONDRAG_*` nach den Schwellen des runden Tachos ist gefolgert.
- **HUD:** nur die nachgebauten Teile sind sichtbar (das Spiel blendet im Drag nicht erst alles aus).
- **Hitze** bleibt über ein Zurücksetzen erhalten (im Spiel offen). Beim Zurücksetzen kommt das Auto auf seine Spur.
- Die Faktoren der Karriere hängen nur an "Karriere ja/nein"; EventDesc +0x148 (Gasgrenze 0.93 auf vier Events) wird
  nicht gelesen.

## Offen

- Querverkehr und die beweglichen Hindernisse (CrossTrafficEmitter), damit auch die Aktions-KI zum Ausweichen.
- Streckenanzeige als senkrechte Linie (`track_map_line`), Drag-Kameras (0x13..0x15, `DragCameras.bin`).
- Auf dem XP-Testrechner und gegen das Original ungeprüft: Zeiten, Spielgefühl des Spurwechsels, ob Motoren im
  höchsten Gang auch im Original so heiß werden. Von Hand gefahren ist noch niemand: geprüft sind Testfahrer, Gegner
  und Hintergrundläufe.
