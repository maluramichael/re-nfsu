# Frontend: Autowahl und Tuning

## Autowahl und Tuning (02.12.2026)

Zwischen Modus und Streckenwahl ([quick-race.md](quick-race.md)) liegen zwei eigene Bildschirme auf Originalpaketen aus FrontB.lzc (`FrontEndFlow::Screen::CarSelect`,
`Screen::Tuning`):

- Autowahl: `MU_QuickRaceCarSelect.fng` über `GarageMain.fng` (Name in `PlayerName_P1`), das Auto zeichnet `MenuMode` in 3D
  mit der Frontend-Lichttabelle davor. Links/rechts wechselt unter allen Tunern (CarTypeInfo +0xc54 == 0) mit Ordner unter
  `Cars/`, Anzeige Hersteller (+0xc0) und Name. Enter führt zur Streckenwahl, C (im Spiel JOY_EVENT_FENG_BUTTON1, "Customize Car") öffnet
  das Tuning, Rücktaste zurück zur Modusauswahl. Ausgeblendet: Vorschaureihe `car_thumb`, `SecondaryCarLogo`, Schloss, Demo-Hinweis.
- Tuning: `MU_PerformanceStats.fng`, Zeilen `Upgrade_1..9` = Motor, Getriebe, Reifen, ECU, Turbo, Bremsen, Gewicht, Fahrwerk,
  Nitro (Pfade 2, 6, 7, 5, 3, 8, 0, 1, 4 in `UpgradeSpec`). Hoch/runter wählt die Zeile ("> "), links/rechts die Stufe 0..3;
  sichtbar bleibt nur das Feld `Upgrade_<Stufe>_<Zeile>` der eingebauten Stufe (0 = S, 4 = U für Junkman, nicht wählbar).
- Das Spiel baut diese Listen im Code (GarageMainScreen 0x4af620, ChooseGaragePerfPath 0x509dd0, GaragePerfTuner 0x50a5d0,
  Caliko06 `docs/re/garage.md`); Preise, Freischaltungen, Wertebalken und Logos sind nicht nachgebaut.
