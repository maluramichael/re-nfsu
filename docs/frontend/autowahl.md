# Frontend: Autowahl und Tuning

## Autowahl und Tuning (02.12.2026)

Zwischen Modus und Streckenwahl ([quick-race.md](quick-race.md)) liegen zwei eigene Bildschirme auf Originalpaketen aus FrontB.lzc (`FrontEndFlow::Screen::CarSelect`,
`Screen::Tuning`):

- Autowahl: `MU_QuickRaceCarSelect.fng` über `GarageMain.fng` (player name in `PlayerName_P1`), das Auto zeichnet `MenuMode` in 3D
  mit der Frontend-Lichttabelle davor. Links/rechts wechselt unter allen Tunern (CarTypeInfo +0xc54 == 0) mit Ordner unter
  `Cars/`. Enter führt zur Streckenwahl, C (im Spiel JOY_EVENT_FENG_BUTTON1, "Customize Car") öffnet
  den CUSTOMIZE RIDE-Knoten (Hub mit Performance und Presets), Rücktaste führt zur Modusauswahl. Ausgeblendet:
  Schloss, Demo-Hinweis.
- Car lists (NFS-6431, `engine/frontend/car_list_flow.cpp`): quick race 0x4bc170, CUSTOMIZE RIDE 0x4c66d0, first career car 0x4c42d0 and trade 0x4c3240 leave out
  locked cars. The list has two ends, left and right do not wrap (0x4bd0f0, 0x4c69f0, 0x4c4570). `car_thumb` shows the row of
  maker logos, `SecondaryCarLogo` the logo of the model (0x4c6970, 0x4c2b00). The names and logos are those of the USA
  ([Regions](#regions)). Tests: `frontend_car_row`, `frontend_profiles`, `career_shop_and_dialog_screens`, `car_names_agree`.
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
  (0x4b061c, 0x4b0fd0, [module-garage.md](../module-garage/style-and-reputation.md#rufsterne-karte-3524)). The word `INCOMING_TEXT` and the
  factors x1 to x5 above the stars take turns, their scripts do that. Only the bank belongs to the career. Tests:
  `car_select_bar_style_reputation`, `customize_ride_bar_style_reputation`.
- Ready-made cars and the career car (NFS-6922, `ready_made_cars` in `engine/frontend/menu_car.cpp`, `FrontEndFlow::offers`
  in `car_list_flow.cpp`): only the car selection has them, CUSTOMIZE RIDE and the first career car do not. Behind the sorted
  cars 0x4bc170 goes through a table of the profile (0x75ee04, count 0x75eef4 in the US exe, 0x10 lower in the European one)
  with four values per car: id, hash of the preset, mask of modes, number of the reward.
  - The table is not data of the exe. 0x4ac220 fills it for a new profile: one car for every style reward of kind 3 (chunk
    0x34a08 of GLOBALB, ten cars, mask 0xff) in the order of the rewards, whose value is the hash of a preset (chunk 0x30220 of
    FrontB). Before them come three cars for online races (mask 8) with the presets ONLINE_RX7, ONLINE_NEON and ONLINE_CELICA.
  - A car for style points is in the list once its reward is reached (byte per reward at 0x758ad8), or with its cheat code
    (kind 6, [Cheat codes](#cheat-codes)). Locked ones are left out. The order is Nismo Sentra, Vortex Integra, Petey
    Pablo, Eddie, Melissa, Samantha, Junkman, Rob Zombie, Mystikal, lostprophets, as in footage of the PC version.
  - The cars for online races go to the front of the list (0x4bc4ab), so CELICA is the first there. They have level 2 on every
    path (0x4ac1cb).
  - The preset brings only the look, so the cars for style points race with the engine of the factory (0x4ac0f0, 0x4b26f0).
    An oddity of the original: the list calls 0x4bc830, which gives the car types 3, 6 and 8 level 2 for the bars. It is meant
    for the online cars, but the Mystikal car is a Celica too: its bars show more than it has in the race. The engine does the
    same.
  - The career car is the last one, while there is a career with a car (0x4bc4ea). It brings its look, its performance parts
    and its unique parts (0x4ac5a0).
  - "Customize Car" is gone for all of them (0x4bcb00, 0x4bd147), the key C does nothing.
  - Tests: `ready_made_cars_rule`, `car_list_ready_made_cars`, `car_list_career_car`, `car_list_other_screens`.
- Tuning: `MU_PerformanceStats.fng`, Zeilen `Upgrade_1..9` = Motor, Getriebe, Reifen, ECU, Turbo, Bremsen, Gewicht, Fahrwerk,
  Nitro (Pfade 2, 6, 7, 5, 3, 8, 0, 1, 4 in `UpgradeSpec`). Hoch/runter wählt die Zeile ("> "), links/rechts sieht eine Stufe 0..3 an,
  Enter führt über die [Marken](../module-garage.md#brands-of-a-performance-part) zum Einbau, auf der eingebauten Stufe weiter zur Streckenwahl;
  sichtbar bleibt je Zeile nur das Feld `Upgrade_<Stufe>_<Zeile>` der gezeigten Stufe (0 = S, 4 = U für Junkman, nicht wählbar).
- The original builds these lists in code (GarageMainScreen 0x4af620, ChooseGaragePerfPath 0x509dd0, GaragePerfTuner 0x50a5d0, Caliko06 `docs/re/garage.md`). The career car choice shows the car price and the garage shows the selected part's price, in CUSTOMIZE RIDE parts are free. The shop describes the chosen level (`MOD_DESC_*`, `upgrade_blurb_hash`). See [performance bars](../module-garage.md#performance-bars).
- Key C in the quick race car list opens the CUSTOMIZE RIDE hub (`0x4bd0c0`), not the tuning page directly; the hub leads
  over Performance to the tuning page. Tests: `frontend_navigation`, `brand_page_quick_race`,
  `menu_mouse_quick_race_parts`.

## Cheat codes

Read in the disassembly of Speed.exe 1.4. The US and the European program have the same 33 codes at 0x706918 (text, kind +0x20, value +0x24). Code: `engine/game/cheat_codes.cpp`, kept in `Career::cheats()`. The list with the texts: [guide](../guide/extras.md#cheat-codes).

**Typing**

- Only the main menu reads codes. Its constructor 0x4b2c30 switches the reading on and forgets what was typed before, its destructor 0x4b2bd0 switches it off. Leaving Statistics with Backspace, as the guides advise, only opens the main menu again and is not needed.
- 0x59e3b0 takes every character of the keyboard and compares the end of the last 32 with each code. Capitals count, Enter is not needed.
- Nothing on the screen or in the sound answers a code (no reader of the mark at 0x737661 found).
- A code holds for every profile until the program ends. Nothing of it is saved (0x59e460 only sets a mark in the table, and the reset 0x59e380 leaves all rows alone). Typing it again changes nothing, except for the drift physics.

**Effect**

| Kind | Codes | What it opens | Source |
|---|---|---|---|
| 0 | 20 cars, value = place in the car table | The car in the quick race and in CUSTOMIZE RIDE. Not as the first car of the career and not for a trade | 0x4bc170, 0x4c66d0 |
| 1 | `seemylvl2parts` | Visual parts, rims and paint of level 2, decals on doors and panels, paint of the muffler. The career still asks for the price, CUSTOMIZE RIDE has them for nothing. No vinyls, and no decals on the hood (level 3) | 0x59e5c0 in 0x507540, 0x50d1f0, 0x4d7eb0, 0x4d8270, 0x5101f0, 0x50c309 |
| 2 | `allmylvloneparts`, `allmylvl2parts` | Performance parts of exactly this level, paint of engine and calipers with level 1. The career still asks for the price and for the level below | 0x59e5f0 in 0x509d70, 0x50ab00, 0x50c0f0 |
| 4 | four, value = mode of the track | All tracks of this kind in the track selection. The kind of the track counts, the first of circuit, drag, drift and sprint in its mask +0x74. So the code for circuits opens them in lap knockout and free run too | 0x59e510 in 0x4b9fa0, 0x4ba530, 0x4bafe0 |
| 5 | `slidingwithstyle` | Every car, also the opponents', drives with the physics of a drift race, in all modes but drag. Points and rules stay those of the mode. Typed again it is off, and a race online switches it off | [0x735fa0] in 0x4607a0, 0x461773, 0x4774a0, 0x479c30, 0x57f2b0; 0x43b900 |
| 6 | 5 ready-made cars, value = hash of the preset | The car in the quick race, without its style points | 0x4bc170 |

- The rules of the career do not see the codes: a tournament that asks for all unlocked performance parts (0x5a1fa0) does not ask for those of a code.
- 0x4e0d90 uses the kinds 0 and 6 as well. Which screen that is, is not known.
- Tests: `tests/test_cheats.cpp`.

## Regions

The original spells three cars by the region it was built for, a constant of the program at `[0x6f21ac]`: 0 USA, 1 Europe, 2 Korea, 4 and 5 other versions. Read in the disassembly of Speed.exe 1.4 and in a running European copy (value 1):

| Car | USA | Europe, 4, 5 | Korea | Source |
|---|---|---|---|---|
| TIBURON, text | `CAR_MODEL_NAME_TIBURON_USA` | `..._EUROPE` (Coupe) | `..._KOREA` (Tuscani) | 0x4c2a50 |
| TIBURON, logo | `SECONDARY_LOGO_TIBURON` | `..._COUPE` | `..._TUSCANI` | 0x4c2b00 |
| MIATA, text and logo | `..._MIATA` | `..._MX5` | `..._MX5` | 0x4c2a50, 0x4c2b00 |
| INTEGRA, maker and logo | `BRAND_NAME_ACURA`, `..._INTEGRA` | `BRAND_NAME_HONDA`, `..._INTEGRA_HONDA` | as Europe | 0x4c6970, 0x4c2b00 |

The engine shows the names of the USA everywhere: `car_model_label`, the logo, the maker and the plate agree (`car_names_agree`). It does not follow the copy of the player, because the region stands only inside the program, which the engine neither needs nor reads, and no data file names it. The European copy carries the texts of the USA too.
