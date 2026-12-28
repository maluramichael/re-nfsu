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
  maker logos, `SecondaryCarLogo` the logo of the model (0x4c6970, 0x4c2b00). The European version renames INTEGRA, TIBURON
  and MIATA, the engine keeps the US names. Tests: `frontend_car_row`, `frontend_profiles`, `career_shop_and_dialog_screens`.
- Order of the lists (NFS-6492, `engine/frontend/menu_car.cpp`): quick race, CUSTOMIZE RIDE, first career car and online sort
  with the comparison 0x4c2bc0 (sort 0x564990): traffic last, then the unlock group (CarTypeInfo +0xc58, 0 = never locked),
  then the rating, then the name. The rating is that of the car without parts, 0x4acb90 stores it once for a new profile, so
  tuning a car does not move it. The list starts with GOLF, CIVIC, PEUGOT, MIATA and ends with SKYLINE, as in footage of the
  PC version. The trade list 0x4c3240 does not use this order: it compares the places in the car table (0x4c3230). Tests:
  `car_list_order`, `car_list_order_rule`.
- Bar and arrows (NFS-6492): the car selection (0x4bbe72) and CUSTOMIZE RIDE (0x4c6dfe) put `MU_HorizontalBrowserBack.fng`
  below their page. Its arrows `Select_arrow_left` and `Select_arrow_right` lie under the mouse areas of the page. Message
  0x50fe8c15 hides `UpgradeLevelIcon`. The screen for the first career car loads no bar.
- Style points and reputation (NFS-6492): `GarageMain.fng` shows them on every screen and in every mode. `Style_P1` gets
  the text 0x29011436 and the style points of the profile (0x4aff90), stars and fields the reputation of the car shown
  (0x4b061c, 0x4b0fd0, [module-garage.md](../module-garage.md#rufsterne-karte-3524)). The word `INCOMING_TEXT` and the
  factors x1 to x5 above the stars take turns, their scripts do that. Only the bank belongs to the career. Tests:
  `car_select_bar_style_reputation`, `customize_ride_bar_style_reputation`.
- **Open:** after the sorted cars the quick race list of the original also has the ready-made cars (table 0x75ee10) and the
  career car (0x4bc4ea), the engine has neither.
- Tuning: `MU_PerformanceStats.fng`, Zeilen `Upgrade_1..9` = Motor, Getriebe, Reifen, ECU, Turbo, Bremsen, Gewicht, Fahrwerk,
  Nitro (Pfade 2, 6, 7, 5, 3, 8, 0, 1, 4 in `UpgradeSpec`). Hoch/runter wählt die Zeile ("> "), links/rechts die Stufe 0..3;
  sichtbar bleibt nur das Feld `Upgrade_<Stufe>_<Zeile>` der eingebauten Stufe (0 = S, 4 = U für Junkman, nicht wählbar).
- Das Spiel baut diese Listen im Code (GarageMainScreen 0x4af620, ChooseGaragePerfPath 0x509dd0, GaragePerfTuner 0x50a5d0,
  Caliko06 `docs/re/garage.md`); Preise sind nicht nachgebaut. The bars are in [module-garage.md](../module-garage.md#performance-bars).
