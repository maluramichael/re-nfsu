# Frontend: Spielerprofile

## Spielerprofile (07.12.2026, Karte 3534)

Dateien: `engine/frontend/profile_screens.*`, `text_entry.h`, `engine/game/profiles.*`. Quellen: Caliko06-Klon (Commit `78f6fc3`) `docs/re/gameflow.md` Abschnitte 6 und 7, `tools/re/save.py` (Dateien des Originals), `census/ghidra/decomp_0x401000_0x4a6800.c` (Konstruktor 0x417700, Profile::CreateNew 0x41cf40, Load 0x41d030, ProfileList 0x41d140 und 0x41d2a0, Delete 0x41dd60). Die Nachrichtenfunktionen des Profilbildschirms (0x4183b0), der Leiste (0x4e6f00) und des Hauptmenüs (0x4b3240) stehen nicht im Ghidra-Export und sind am Speicherabbild der eigenen Installation gelesen.

### Ablauf

- Die Startfolge des Originals (Tabelle 0x6fa1a4) endet mit `LS_Splash_PC.fng` und `MU_UG_NewOrLoad_PC2.fng`: die Profilwahl kommt vor dem Hauptmenü. `LS_Splash_PC` ist nicht gebaut.
- Zurück (Rücktaste oder Escape) im Hauptmenü fragt in `GenericDialog.fng` (0xea9cda09, "This will log you out of the game", Cancel vorgewählt) und führt zur Profilwahl. `GenericDialog.fng` und `GenericOKDialog.fng` liegen in `Global/GLOBALB.BUN`.
- Nach einem Rennen bleibt das Profil geladen.

### Bildschirm

- `MU_UG_NewOrLoad_PC2.fng`: `NewProfile`, darunter fünf Zeilen `Player_DATA_01..05` mit den Knöpfen `menubar1..5`. Zuletzt benutzte Profile stehen oben. Mit Profilen ist das erste gewählt, sonst `NewProfile`. Hoch und runter rollt die Liste, über dem ersten Profil liegt `NewProfile`, kein Umlauf. Die Beschreibung wechselt zwischen "Enter new profile here" und "Load your existing profile".
- Leiste `PC_menubar.fng` mit Quit, Next und Delete Profile (die drei `*_tag`-Objekte des Pakets). Tasten Q (0x4e7067) und D (0x4e71e3).
- Delete fragt "Are you sure you want to delete the profile named %s?", Quit "QUIT TO WINDOWS ?", beide mit vorgewähltem Cancel. Zurück und Escape tun auf der Seite nichts (beim Tippen löscht bzw. bricht die Taste die Eingabe ab).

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
