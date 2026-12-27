# Frontend: Autowahl und Tuning

## Autowahl und Tuning (02.12.2026)

Zwischen Modus und Streckenwahl ([quick-race.md](quick-race.md)) liegen zwei eigene Bildschirme auf Originalpaketen aus FrontB.lzc (`FrontEndFlow::Screen::CarSelect`,
`Screen::Tuning`):

- Autowahl: `MU_QuickRaceCarSelect.fng` über `GarageMain.fng` (player name in `PlayerName_P1`), das Auto zeichnet `MenuMode` in 3D
  mit der Frontend-Lichttabelle davor. Links/rechts wechselt unter allen Tunern (CarTypeInfo +0xc54 == 0) mit Ordner unter
  `Cars/`. Enter führt zur Streckenwahl, C (im Spiel JOY_EVENT_FENG_BUTTON1, "Customize Car") öffnet
  das Tuning, Rücktaste zurück zur Modusauswahl. Ausgeblendet: Schloss, Demo-Hinweis.
- Car lists (NFS-6431, `engine/frontend/car_list_flow.cpp`): quick race 0x4bc170, CUSTOMIZE RIDE 0x4c66d0, first career car 0x4c42d0 and trade 0x4c3240 leave out
  locked cars. The list has two ends, left and right do not wrap (0x4bd0f0, 0x4c69f0, 0x4c4570). `car_thumb` shows the row of
  maker logos, `SecondaryCarLogo` the logo of the model (0x4c6970, 0x4c2b00). **Open:** the original sorts the list (0x4c2bc0:
  tuner, locked, rating, name), the engine keeps the order of the game file; the European version renames INTEGRA, TIBURON and
  MIATA, the engine keeps the US names. Tests: `frontend_car_row`, `frontend_profiles`, `career_shop_and_dialog_screens`.
- Tuning: `MU_PerformanceStats.fng`, Zeilen `Upgrade_1..9` = Motor, Getriebe, Reifen, ECU, Turbo, Bremsen, Gewicht, Fahrwerk,
  Nitro (Pfade 2, 6, 7, 5, 3, 8, 0, 1, 4 in `UpgradeSpec`). Hoch/runter wählt die Zeile ("> "), links/rechts die Stufe 0..3;
  sichtbar bleibt nur das Feld `Upgrade_<Stufe>_<Zeile>` der eingebauten Stufe (0 = S, 4 = U für Junkman, nicht wählbar).
- Das Spiel baut diese Listen im Code (GarageMainScreen 0x4af620, ChooseGaragePerfPath 0x509dd0, GaragePerfTuner 0x50a5d0,
  Caliko06 `docs/re/garage.md`); Preise sind nicht nachgebaut. The bars are in [module-garage.md](../module-garage.md#performance-bars).
