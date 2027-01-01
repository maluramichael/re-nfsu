# XP-Build: Verlauf der Runden 1 und 2 (30.11.2026)

Archiv, Stand von damals. Der aktuelle Stand steht in [`../xp-build.md`](../xp-build.md).

## Meilensteine

Jeder Meilenstein endet mit einem Lauf auf dem XP-Testrechner und einem Screenshot. Die in den Dokus genannten Bilder liegen im eigenen Bilderordner, nicht im Repo (sie zeigen Spielgrafik).

| Nr | Inhalt | Fertig, wenn |
|---|---|---|
| 1 | Fenster, D3D9-Gerät, Chunk-Leser, JDLZ, TPK, ein Auto-Modell mit Texturen, Kamera dreht um das Auto | RX7 steht texturiert im Fenster auf dem XP-Testrechner |
| 2 | Strecke: Sektionen aus `STREAML1RA.BUN` (0x80034100) mit Platzierungen und Solids, freie Kamera | ein Stück Olympic Square ist zu sehen |
| 3 | Kollision (0x34130..34), Auto fährt mit einfacher Physik auf dem Boden, Verfolgerkamera | Auto lässt sich mit der Tastatur über die Strecke fahren |
| 4 | Physik nach `physics.md`, Route und Runden (0x34148/49), Zeitmessung | eine Runde wird gezählt |
| 5 | Ton (Motor), DirectInput, Gegner auf der Ideallinie | Rennen gegen KI bis zum Ziel |
| 6 | Hauptmenü aus den FEng-Paketen (0x30203/0x30210), Streckenwahl, Rennen starten | vom Menü ins Rennen und zurück |

## Stand Runde 1 (30.11.2026, Integration der acht Pakete auf dem Entwicklungsrechner)

Alle Läufe dieses Stands auf dem Entwicklungsrechner (Windows 11, RTX 3090). Auf dem XP-Testrechner (XP) ist der Stand nach der Integration noch nicht gelaufen; die XP-Tauglichkeit ist nur über die Importe und den PE-Kopf geprüft.

| Nr | Stand |
|---|---|
| 1 | erledigt, auf dem XP-Testrechner gelaufen (Screenshot `nfsu-20261130-153153.png`). Seit car_visual: Serienauto aus der Teile-Datenbank mit Rädern, Lack aus Lackteil und DOORLINE, Fenster und Lichter über die Texturumleitung (`20261130-165722-nfsu-car.png`) |
| 2 | erledigt auf dem Entwicklungsrechner: Stadt mit Streckendaten (Sektionswahl über Grenzpolygone 0x446400, Detailstufen, Himmel, Straße mit richtigem Alpha), seitenrichtig (`20261130-165722-nfsu-track.png`). XP-Testrechner offen |
| 3 | erledigt auf dem Entwicklungsrechner: Streckenkollision aus TRACKB, Fahrphysik nach PhysicsMover, Verfolgerkamera, Wände über Kugelkontakte (`20261130-165722-nfsu-race-start.png`, `-race-1102.png`). Mit der Tastatur auf dem Entwicklungsrechner nicht gefahren (Läufe ohne Tastatur), Fahrt über `-autodrive` |
| 4 | erledigt auf dem Entwicklungsrechner: Runden und Ziel werden gezählt. Headless (`race_sim_1001_circuit`): vier Autos fahren eine Runde 1001 ohne Rücksetzung, Ziel nach 152 bis 202 s. Im Spiel (`nfsu.exe -mode menu -keys accept,accept,accept -autodrive -laps 1`): ECLIPSE 2:31.89, CIVIC 2:37.64, FOCUS 2:41.14, RX7 3:22.36 |
| 5 | teilweise: Rennen gegen drei KI-Gegner bis ins Ziel (siehe 4), Motorschleife mit Tonhöhe nach Drehzahl und Rennlied über DirectSound (Log `Ton: Motor Familie 1`), noch nicht angehört. DirectInput fehlt. Die KI ist eine eigene Routen-KI, nicht die Straßennetz-KI des Spiels |
| 6 | erledigt auf dem Entwicklungsrechner: Hauptmenü → QUICK RACE → CIRCUIT → Market Street → Rennen 1001 → nach dem Ziel zurück ins Hauptmenü, belegt im Log `20261130-nfsu-menu-race-menu.log` und den Bildern `-menu.png`, `-menu-track.png`, `-menu-race.png` |

Bilder dieses Stands: `20261130-165722-nfsu-*.png` (car, car-skyline, track, track-walls, menu, menu-track, default, race-start, race-drive, race-1102, menu-race), erzeugt mit `pwsh -File tools/shots.ps1 -Copy <ordner>`.

## Integration Runde 1 (30.11.2026)

Acht Pakete aus parallelen Worktrees, nacheinander mit `git merge --no-ff` auf master: collision, vehicle, car_visual, world_render, race, frontend, audio, validation. Textkonflikte gab es keine, aber diese Bruchstellen:

| Befund | Beleg | Lösung |
|---|---|---|
| world_render (`assets/track_stream`) und race (`assets/track_data`) hatten je ein `nfsu::TrackInfo` mit `load_track_infos`, LNK2005. Dazu deutete world_render +0x74 als Himmels-Hash, race und frontend als Modusmaske | Linkerfehler nach dem Merge von race | eine Fassung in `track_data` (mehr Felder, +0x74 Modusbits). Die Merges von frontend, audio und validation liefen vor diesem Fix, der Bau dazwischen war rot |
| `Mat4::look_at` spiegelte die Welt links/rechts | world_render (SGN_SPEEDLIMIT45), car_visual (Bildtest mit Spiegelmatrix) | `look_at` wie `world_view_matrix`, Test `Mat4::look_at gleich world_view_matrix`, Spiegelmatrix im Autotest entfernt |
| Echte Wände (Flag 2) erreichte die Fahrphysik nicht: `GroundSource` liefert nur Boden, `Vehicle` hatte keinen Weg für Kontakte von außen | module-collision.md, module-vehicle.md "Wände wirken nur, solange das Auto aufliegt" | `Vehicle::resolve_contact`, zwei Kugeln je Auto (vorn, hinten, r = 1 m), nur der tiefste Kontakt je Kugel |
| Die Route läuft an Kurven über den Gehweg und an Parks bis rund 35 m quer durch Flächen ohne Boden (1001 bei 2108..2236 m), auf geteilten Straßen über den Mittelstreifen. Die KI fuhr in Wände | Sichtprüfung `-walls` auf 1102 bei (1443, -290): Wände liegen genau auf dem Gehweggeländer, Routenknoten 4 dahinter | `AiDriver::build_line`: je 2 m die kleinste seitliche Verschiebung bis 40 m, die Boden hat, 1,6 m von Wänden entfernt und vom vorigen Punkt ohne Wand erreichbar ist; dazu Sichtprüfung des Zielpunkts |
| `Vehicle` blieb an einer steilen Bodenkante (eigene Regel `is_wall` des Kollisionsmoduls) für immer stehen, wenn es davon wegfuhr | 1001 bei (1414, -925): Position fest, Tempo wächst | nur zurück auf die alte Stelle, wenn das Auto in den Hang hinein fährt |
| Im Countdown legte die Automatik bei Bremse und Stillstand den Rückwärtsgang ein, Autos fuhren rückwärts | Log: bei LOS alle Autos in Gang -1 mit bis 35 km/h | Countdown hält mit der Handbremse |
| Szenario `rennstart_1001` erwartete 423 Sektionen, `City` ohne Strecke lässt seit world_render die 17 Rennüberlagerungen 2601..2699 weg | nfsu_validate: "ist 406" | Erwartung 406 mit Begründung |

Eigene Regeln der Integration (nicht aus Speed.exe) stehen in `engine/game/race_simulation.h`: Wandkontakt über Kugeln, Handbremse im Countdown, KI-Linie und Sichtprüfung, Zurücksetzen festgefahrener KI-Autos (8 s ohne 10 m Weg, auf den Routenpunkt 30 m voraus). Rückwärts fährt die KI über die Bremse, weil die Automatik in `vehicle.cpp` erst bei Stillstand und Bremse den Rückwärtsgang einlegt und dann Gas und Bremse tauscht.

## Runde 2: Umsetzung nach dem Original (30.11.2026)

Ziel: Fahrgefühl, rollende Bewegungen, Grafik und Effekte exakt wie im Original, nach dem Dekompilat von Caliko06 (`census/ghidra/decomp_*.c`), eigenem Disassembly des Speicherabbilds und den entschlüsselten Original-Shadern (`.local/game/fx/*.efx`, XOR 0xAA, nicht im Repo). Sechs Pakete aus parallelen Worktrees, nacheinander mit `git merge --no-ff` auf master: dynamics, camera, car_render, world_render, effects, hud, danach in einem eigenen Schritt verdrahtet. Einzelheiten, Belege und Vermutetes je Paket: `module-dynamics.md`, `module-camera.md`, `module-car_render.md`, `module-world_render.md`, `module-effects.md`, `module-hud.md`.

### Bruchstellen beim Zusammenführen

Textkonflikte gab es keine. effects und hud wurden ohne Bau dazwischen gemergt, der Bau danach war grün.

| Befund | Beleg | Lösung |
|---|---|---|
| camera ergänzte die senkrechte Geschwindigkeit aus der Höhenänderung je Bild, weil das alte `Vehicle` nur waagrecht lieferte. Seit dynamics ist `velocity()` die 3D-Geschwindigkeit des Körpers (car+0x70) | `camera_target.h` `velocity_horizontal_only` | aus |
| Test `chase_camera_follow` erwartete das Auge genau 1,7 m über dem Auto und waagrechten Blick. Mit dynamics nickt die Karosserie beim Beschleunigen; am Boden behält die Blickrichtung die Neigung aus Achse und Fahrtrichtung (0x48b530, abgebaut wird sie nur in der Luft) | Lauf: Neigung 0,52 Grad, Auge 1,65 m | Prüfung auf Neigung unter 2 Grad und Höhe 1,7 ± 0,1 m |
| `game_projection` zweimal: camera (y oben, Spieleransicht) und world_render (Rohform von 0x40dd00 mit y unten für den Scheinwerfer), LNK2005 | Linkerfehler nach dem Merge von world_render | world_render-Fassung heißt `game_projection_ydown` |
| Straßenlampen zweimal: City (0x544f30 mit Sektionswahl 0x544e90) und effects (alle Lampen bis 200 m) | beide Integrationsnotizen | nur City zeichnet sie; `RaceEffects` bekommt kein `set_track` und zeichnet nur den Schein der Autolichter |
| `City::draw` zeichnet die Autos über den Rückruf `draw_cars`, die Unschärfe muss nach der Welt und vor den Autos laufen (0x409580) | `scene/city.h`, `fx/race_effects.h` | `fx->after_world()` als erste Zeile im Rückruf |
| Drei Besitzer von D3DPOOL_DEFAULT-Zielen: Cubemap, Spiegelziel, Szenen- und Unschärfeziele. Ein Reset bei Größenänderung oder verlorenem Gerät scheitert, solange eines lebt | `car_environment.h`, `city.h`, `race_effects.h` | `Mode::release_device_resources()`, `main.cpp` ruft es vor `Device::resize` und bei `D3DERR_DEVICENOTRESET`; City behält ihr Spiegelziel (`keep_device_resources(true)`). Ohne Lauf geprüft, `-shot` löst kein Reset aus |
| Rücklicht-Schein und Bremslicht brauchen die Bremse jedes Autos, auch der KI | Integrationsnotiz effects | `SimRacer::last_controls` (Eingaben des letzten Physikschritts) |

### Was jetzt wie im Original ist

| Modus | Nach dem Original (Adressen in Speed.exe 1.4) | Eigenes oder vermutet |
|---|---|---|
| `race` Fahren | PhysicsMover 0x4774a0 mit n = int(dt / 0.0044) + 1 Teilschritten (0x46aa40), starrer Körper mit Impuls und Drehimpuls (0x585410, 0x585810), vier Federbeine mit Bodenabfrage, Feder, Dämpfer, Stabilisator und Vorspannung (0x588580, 0x477100), Radlast 0x586f10, Raddrehung 0x587170, Reifen mit Haft- und Gleitzweig, Seitenkrafttabellen und Reibkreis (0x587330, 0x587740, 0x587830), Längskräfte 0x478570, Motor mit Begrenzer (0x46cff0, 0x46ca90), Antriebsstrang mit Kupplung, Sperrdifferenzial und Automatik (0x46db60, 0x46e5b0), Pedale mit Rückwärtsgang 0x461a60, Ackermann-Lenkung und Lenkgrenzen (0x588240, 0x460a80, 0x460de0). Wanken, Nicken und Einfedern entstehen aus der Physik (Wanken in der Kurve 1,80 Grad, aus Federn und Stabilisator gerechnet 1,76 Grad) | Wandreaktion (Stoß am Eckpunkt, Stoßzahl 0.2, Reibung 0.3), Startzustand Leerlauf mit offener Kupplung, Belag immer Asphalt |
| `race` Autos | car.efx Technik `car` als vs/ps_2_0, Kugelflächen-Licht aus den sieben Studiolichtern der Renntabelle 0x6f3e78 (0x5416e0, 0x541bf0, 0x541fc0, 0x542e40) mit Lichtrahmen aus 0x40b780, Materialkonstanten 0x40fae0 mit Flag-Regel 0x80/0x100, Zustände 0x40f3d0, Cubemap 128 A8R8G8B8 / D24S8 (0x40b340) aus der Stadt, Lackhaut mit GLOSS-Maske und Türlinie (0x5a9ce0), Schatten <AUTO>_SHADOWIG als 4x4-Gitter (0x56dc30). Räder aus der Physik: Lenkwinkel je Rad, Drehwinkel (wheel+0x24), Einfederung (Suspension+0x1c); Karosserie aus `Vehicle::world_matrix` | Radachsen der Schnittstelle (FUN_0042a120 nicht gelesen), Mischgewichte der Lackhaut, Schatten auf einer Ebene statt Bodenabfrage, keine Vinyls, keine Laternen im Autolicht |
| `race` Welt | world*.efx Technik 0 (0x40e180), Effektwahl je Mesh (0x40c890, 0x40c910), Straßenspiegelung 320 x 240 mit Flags 0x858 und Autos, Scheinwerferkegel mit Textur HEADLIGHTS und Rampe (0x40e560), Lampen-Flares mit Ausblendung 32000..40000 (0x5447c0, 0x5443f0), UV-Verschiebung (0x40ec20, 0x40ec90), Texturanimation 0x545ea0 | Zuschauer ohne Knochenanimation, Zeitbasis der Animation vermutet |
| `race` Kamera | CubicCameraMover 0x48bcb0 mit Hermite-Nachführern 0x593d40 für Sichtfeld, Auge, Blickpunkt und Blickrichtung, Zeiten aus tTable 0x705c70, Nachziehen beim Beschleunigen (über 4 Bilder gemittelt, 0x48ec00), Nachhängen in Kurven (0x705b20), Nivellierung in der Luft, Wandprüfung 0x4838e0, Projektion 0x40dd00 mit festem waagrechtem Feld (4:3: 64,9 Grad senkrecht), Kamerastoß 0x575200/0x575040, Sprung- und Crashkamera mit Zeitlupe (0x426930, 0x429cf0, 0x42da40), Rückblick (Ereignis 0x76, Taste B oder Strg), Ansichtswechsel fern, nah, Haube (0x42e020) | Standpunkt und Sichtfeld der Sprungkamera, Crashkamera ohne Stoßimpuls zwischen Autos |
| `race` Effekte | Geschwindigkeitsunschärfe 0x40cd40 (ab 25 m/s, voll ab 125 m/s, t höchstens 0.65, Kette 0x40d370, 0x40d090, 0x40d6e0), Szenenziel ohne Halbpixel-Ausgleich (0x40a580), Partikelsystem 0x402d30/0x403a60/0x404110 mit den 90 Definitionen aus Chunk 0x35021, Reifenqualm, Spritzer und Fehlzündung nach 0x4286a0/0x569a00 mit Oberflächentabelle 0x6ef2d0, Lichtschein der Autolichter aus den Markern (0x56cc40, 0x56d8d0) | Stoßfunken fehlen (kein Wandereignis aus der Simulation), Belag je Rad immer ROAD, Schlupf-Einheit vermutet |
| `race` Anzeige | HUD_SingleRace.fng aus INGAMEB.BUN mit Originaltexturen und -schriften: Sichtbarkeitsmaske (0x4a8e40, 0x4a9540, 0x42e620), Drehzahlmesser 0x4a0f50/0x4a0ea0, Tacho und Gang (Tabelle 0x6fb7b0), Runden und Rundenzeiten 0x4a1820 mit FormatRaceTime 0x586580, Platz 0x4a01a0, Countdown 3/2/1/GO (0x434d10, 0x434dd0, 0x4a8000), Falschfahrt 0x4a3c60, Rennende 0x4a7d60, Karte 0x58e810 mit Modustabelle 0x5912b0 | Mischung der Karte (MODULATE2X) und Symbolausrichtung vermutet, Startlinie = erster Startplatz statt Rennen +0x554/+0x558, Uhr beginnt bei 1 s (0 heißt im Spiel "nicht gesetzt"), keine Nitroanzeige |
| `track` | Welt wie im Rennen mit Spiegelung (das stehende Auto gespiegelt) und Scheinwerfer des stehenden Autos, Auto mit car.efx, Rennlicht und Cubemap aus der Stadt | freie Kamera, Projektion `Mat4::perspective` mit 0,9 rad |
| `car` | car.efx mit Frontend-Lichttabelle 0x6f3e18 und Schatten _SHADOWFE | ohne Cubemap (keine Garage als Welt, entspricht Grafikstufe 0), Kamera und Hintergrund eigen |
| `menu` | unverändert seit Runde 1 | |

Weitere Abweichungen der Integration: In die Cubemap-Seiten kommt die Welt ohne Straßenspiegelung und Scheinwerfer und ohne Partikel und Schein (im Original laut 0x409580 Welt, Partikel und Lichtschein). Gespiegelte Autos haben keinen Schatten. Schaltlicht nur ohne Automatik (Spieler +0x23). Der Fenstertitel zeigt nur noch die Strecke, der Stand steht weiter alle 5 s in `nfsu.log`, dazu die mittlere Bildzeit.

Bilder: `runde2-integration-*.png` (car, car-skyline, car-golf-8s, track, track-walls, menu, menu-track, default, race-countdown, race-start, race-drive-10, -25, -45, -70, menu-race, race-1102, qualm-1102-17s, qualm-1102-19s). Bilder der Paket-Worktrees vor dem Entfernen gesichert unter `runde2-worktree-shots/paket1..6/`, erzeugt mit `pwsh -File tools/shots.ps1`.

## Prüfung

| Prüfung | Ergebnis (30.11.2026, Entwicklungsrechner, Stand Runde 2) |
|---|---|
| `pwsh -File tools/build.ps1` | baut `nfsu.exe`, `nfsu_test.exe`, `nfsu_validate.exe` unter `/W4 /WX`, nach jedem Merge gebaut (effects und hud zusammen) |
| `nfsu_test.exe .local/game` | BESTANDEN: 140 Fälle, 962 Prüfungen, 0 Fehler. Darin die KI-Rennen 1001 (`race_sim_1001_circuit`) und 1102 (`race_sim_1102_sprint`) bis ins Ziel und 150 s Kamerafahrt auf 1001 (`camera_race_sim_1001`: 13 Kamerastöße, keine Sprungkamera, aber Ruck Auge-Auto bis 1,56 m, siehe offene Punkte) |
| `pwsh -File tools/validate.ps1` (8 Instanzen, 10 s) | 254 Dateien, 360 Bilder, 2 Fehler (beide bekannt: `STREAML1RX.BUN` TRN_GUARDRAIL_01, Strecke 1099), 49 Warnungen, gleich wie Runde 1. `nfsu_validate` zeichnet Autos noch über gfx/Model ohne car.efx |
| `pwsh -File tools/shots.ps1` | alle 17 Läufe Exit 0 mit Bild, angesehen: Countdown "2" in der Mitte, Rennen mit `-autodrive` nach 10, 25, 45 und 70 s (Spiegelung der Autos auf nasser Straße, Scheinwerferkegel, Lampen-Flares, Rennanzeige mit Karte), 1102 im Drift mit sichtbarem Wanken und Spiegelung der Stadt in der Heckscheibe, 1102 nach 17 und 19 s mit Reifenqualm (Qualmstärke im Log bis 0.55, Schlupf bis 53 m/s) und WRONG WAY. Die helle Fläche der Karte ist kein Zustandsleck: über der Füllfarbe des HUD-Tests (0xff203040) vor `hud->draw` sieht die Anzeige aus wie `runde2-hud-drive1.png` |
| Bildzeit im Rennen | CPU je Bild (02.12.2026, Messung in der Hauptschleife): Update 0,2 ms, Zeichnen 2 ms, Cubemap davon rund 1 ms. Die 22 bis 26 ms stecken ganz im Present: Die Sitzung läuft über einen Remote-Anzeigeadapter mit 32 Hz, VSync bremst auch das Menü (0,15 ms Zeichnen) auf 22 ms. Die Bildzeit im Log taugt auf dem Entwicklungsrechner so nicht als Leistungsmaß |
| Menü → Rennen → Menü | `nfsu.exe -mode menu -keys accept,accept,accept -autodrive -laps 1`: ECLIPSE 2:29.77, FOCUS 2:32.74, RX7 2:37.46, CIVIC 2:39.68, danach zurück ins Hauptmenü, Exit 0 |
