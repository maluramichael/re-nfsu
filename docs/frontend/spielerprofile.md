# Frontend: Spielerprofile

## Spielerprofile (07.12.2026, Karte 3534)

Dateien: `engine/frontend/profile_screens.*`, `text_entry.h`, `engine/game/profiles.*`. Quellen: Caliko06-Klon (Commit `78f6fc3`) `docs/re/gameflow.md` Abschnitte 6 und 7, `tools/re/save.py` (Dateien des Originals), `census/ghidra/decomp_0x401000_0x4a6800.c` (Konstruktor 0x417700, Profile::CreateNew 0x41cf40, Load 0x41d030, ProfileList 0x41d140 und 0x41d2a0, Delete 0x41dd60). Die Nachrichtenfunktionen des Profilbildschirms (0x4183b0), der Leiste (0x4e6f00) und des Hauptmenüs (0x4b3240) stehen nicht im Ghidra-Export und sind am Speicherabbild der eigenen Installation gelesen.

### Ablauf

- Die Startfolge des Originals (Tabelle 0x6fa1a4) endet mit `LS_Splash_PC.fng` und `MU_UG_NewOrLoad_PC2.fng`: die Profilwahl kommt vor dem Hauptmenü.
- Zurück (Rücktaste oder Escape) im Hauptmenü fragt in `GenericDialog.fng` (0xea9cda09, "This will log you out of the game", Cancel vorgewählt) und führt zur Profilwahl. `GenericDialog.fng` und `GenericOKDialog.fng` liegen in `Global/GLOBALB.BUN`.
- Nach einem Rennen bleibt das Profil geladen.

### Title page (NFS-7655)

`LS_Splash_PC.fng` stands between the title film and the profile choice, in both start sequences (0x6fa1a4 and 0x6fa1bc). Speed.exe 1.4: constructor 0x4df1d0, messages 0x4df400.

- The constructor writes the version 1.4.0 (0x449f20) and hides `LicenseBlurb`. The region is hidden in the package.
- "Press enter to continue" fades in for 4.8 s. Until then the page locks all input of the menus: its messages 0x5d4ce32d and 0x59bed120 switch the flag that keyboard and mouse check (0x4f0ba0, 0x4eff32). The song popup starts at the end of the fade too (0x35f8620b, 0x4df41e).
- Enter or a click anywhere goes on, with the sound `FE_SOUND_MENU_START`, which has the same id as Select. Escape and the other keys do nothing.
- After 30 s without a key (0x6ccac0) the title film starts again and leads back to this page, without end.
- The original has no switch that skips it. Here `skip_intro` leaves it out together with the films (the default); `-intro` shows it.

Engine: `engine/frontend/splash_screen.*` and `start_flow.cpp`, `ModeRequest::splash` for the way from the film. Without profiles (test switches) the main menu follows. Tests: `frontend_splash_before_profiles`, `frontend_splash_waits`.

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

### Settings per profile (NFS-6426)

Original (Speed.exe 1.4): next to the save game every profile has `<name>.opt` (written by 0x41e200, read by 0x41e330: sound, race presets, HUD and camera of each player, song list) and `<name>.cfg` (0x41c7a0, 0x41c680: graphics details and controls). Create 0x41cf40, load 0x41d030 and the automatic save 0x4c96f0 write both, delete 0x41dd60 removes them.

Engine: `engine/config/profile_options.*`, one file `profile-<Name>.ini` with the keys of the OPTIONS menu as in `nfsu.ini`.

- A profile without this file starts with the values of `nfsu.ini`, so profiles from older versions keep their settings.
- With a profile loaded, OPTIONS, the pause menu and the F10 menu save these keys to the profile. `nfsu.ini` keeps its values.
- The file also remembers the values of `nfsu.ini` (`ini.<key>`). A key that was changed in the launcher since then wins over the profile when it is loaded. The controls change as a whole, so that no key serves two actions. This rule is our own, the original has no launcher.
- Window mode, resolution, scaling, borders, language and the other keys of `nfsu.ini` belong to the computer and stay common to all profiles. The original keeps its graphics details in the `.cfg` of the profile.
- Hidden runs do not read `nfsu.ini`; there a profile plays with what it saved.

### Save games (NFS-6426)

`PC_LoadSave.fng` (constructor 0x416d10, messages 0x417290, rows 0x416fc0) in `engine/frontend/load_save_screen.*`: eight rows with name and date, "------------" in a free one. OPTIONS, SAVE/LOAD (0x4d3b60) leads there with "Save" or "Load", SAVE in the Underground menu (0x4eaff0) with "Save". Back returns to where it was opened.

- Save: Accept on a free row starts typing the name in the row (0x416f40), at most 18 letters and digits. An empty name or Escape cancels. A used row asks "Overwrite Existing Save Game?" first (0x417210). Then the save game and the running state of the profile are written (0x417060). "Save Failed" (0x4170a0) offers Retry, which asks for the name again.
- Load: a free row does nothing, a used one asks first (0x4171a0). Then the loaded career is the running state and is saved as such (0x417160), the page stays open. "Load Failed" (0x417100) offers Retry; the running career is unchanged then.
- A save game holds the career with garage and records, not the options (0x4ab120, 0x4ab200).
- Files: `profile-<Name>-save-<1..8>.txt`, a line `nfsu-save 1`, name, date, then the text of `Career::save`. The original writes `<name><n>.ugd` (0x41d8a0). Deleting the profile deletes them.
- The date reads `2026-12-27 13:05` in every language. The original uses the short date format of Windows.
- Without a profile (`-career`) SAVE/LOAD reports "disabled" and SAVE in the Underground menu writes the career file as before.

### Testschalter

Profile gibt es nur beim normalen Spielen oder mit `-profiles <ordner>` (auch im Hintergrund). Mit `-career`, mit `-keys` ohne `-profiles` und in Hintergrundläufen läuft alles wie vorher ohne Profilwahl; `-event-id` verlangt `-career`; `-autopilot` legt seine Profile in einen eigenen Ordner. `-keys` kennt zusätzlich `type:<Name>`, `escape`, `delete` und `quit`, z. B. `-profiles .local/profile -keys accept,type:Max,accept`.

### Freischaltungen und Name

- Mit geladenem Profil gelten die Sperren des Schnellrennens von Anfang an (0x5a1630, 0x5a16f0). Acht Autos mit CarTypeInfo +0xc58 == 0 sind immer frei (0x4bc170), zwölf erst nach ihrem Event.
- Der Profilname ist der Fahrername in Ergebnis, Turnierwertung, Dragstatistik und Driftrangliste (im Original DriverInfo mit dem Namen aus 0x7588c4).

### Driver Profile dialog and package bars

- `Screen_MU_Main_PC::NotificationMessage 0x4b325a` (inside `0x4b3240`): when the main menu is shown without a loaded profile, it opens `GenericDialog.fng` once with "Driver Profile", "Create Profile" and "Load Profile", focus on Load Profile (Cancel / Back only closes the dialog). Create Profile opens `MU_UG_NewOrLoad_PC2.fng` on `NewProfile`, Load Profile on the existing profile. Engine: `FrontEndFlow::show_driver_profile_prompt`, test `frontend_driver_profile_dialog`. The original's `[screen+0x48]` byte is only cleared by the constructor and the dialog code; the prompt is therefore our hook for the main menu without a profile.
- The two white bars `White16x21` at the lower right of `MU_UG_NewOrLoad_PC2.fng` (GUIDs 0x8e1a and 0x8e1e, 60 x 14 and 80 x 14 at y = 151) are not referenced by the constructor 0x417700 or the message handler; the original leaves them visible. The engine does the same (`frontend_driver_profile_dialog`).

### Offen

- Am Bild geprüft sind nur die eigenen Aufnahmen (Bilderordner `3534/`, mit `-profiles`, `-keys` und `-shot`), ein Vergleich mit dem Original fehlt.
- `PlayerName_P1` in `GarageMain.fng` shows the name of the player (0x4b09ed). Without a profile the engine shows the name of the car there. The bank (`cashola`) is shown in career mode only. Tests: `frontend_profiles`, `garage_name_plate`.
- Maus (Zeilen, Rollpfeile, Leiste): [mouse.md](mouse.md).
- Tests: `profiles_names_and_saves`, `profiles_keep_the_save_from_before`, `profiles_name_entry_rules`, `frontend_profiles`, `frontend_profiles_list`, `frontend_profiles_off`, `profile_options_text`, `options_per_profile`, `profile_save_slots`, `load_save_screen`, `load_save_screen_loads`, `load_save_from_underground`.
