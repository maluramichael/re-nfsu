# Frontend: Autowahl, Hintergrundszene, Spielerprofile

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
