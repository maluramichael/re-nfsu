# Setup (re-nfsu-setup.exe)

Karte 3332. Vorgaben: re-playbook `HANDBUCH.md` Abschnitte 12, 14 und 18. Übernommen und angepasst vom Setup in re-sacredgold und re-silver (`setup/` und `docs/installer.md` dort, eigener Code desselben Autors).

## Was das Setup tut

Ein Win32-Programm mit einem englischen Dialog (`HANDBUCH.md` Abschnitt 2), gebaut wie die Engine (v141_xp, statische Runtime, Subsystem 5.01). Es enthält `nfsu.exe` (`RCDATA` 2000), `re-nfsu-launcher.exe` (`RCDATA` 2001) sowie `LICENSE` (2002), `NOTICE` (2003) und `THIRD_PARTY.md` (2004) aus dem Repo-Wurzelordner, keine Spieldateien.

1. Spielordner: vorbelegt aus dem eigenen Apps-Eintrag (letzte Installation), sonst aus dem Eintrag von EA (`HKLM\SOFTWARE\EA GAMES\Need For Speed Underground`, Wert `Install Dir`, als 32-Bit-Programm unter `WOW6432Node`), sonst "Browse...".
2. Prüfung der Pflichtdateien (`engine/config/game_folder.cpp`, derselbe Code wie im Launcher und im Test). Fehlt eine oder ist sie leer, nennt das Fenster sie und "Install" bleibt aus.
3. Installieren nach `%LOCALAPPDATA%\Programs\re-nfsu`, ohne Adminrechte: `nfsu.exe`, `re-nfsu-launcher.exe`, `LICENSE.txt`, `NOTICE.txt` (Apache-2.0 und Nennung des Urhebers, #3637) und `THIRD_PARTY.txt` (fremde Quellen), eine Kopie des Setups, Verknüpfung "re-nfsu" auf den Launcher im Startmenü und auf Wunsch auf dem Desktop, Apps-Eintrag unter `HKCU\...\Uninstall\re-nfsu` (Wert `GameDir` merkt den Spielordner). Der Ordner des Spiels wird nur gelesen.
4. Deinstallieren (Knopf im Setup oder Apps-Eintrag): Engine, Launcher, `LICENSE.txt`, `NOTICE.txt`, `THIRD_PARTY.txt`, Setup-Kopie, Logs, Verknüpfungen und Apps-Eintrag weg. `nfsu.ini`, `launcher.ini`, der Ordner `nfsu-profiles` mit den Spielerprofilen und ein alter Spielstand `nfsu-career.txt` bleiben, dann bleibt auch der Ordner. Die Setup-Kopie löscht ein `cmd`, das es nach dem Ende bis zu eine Minute lang etwa jede Sekunde versucht.

Still: `re-nfsu-setup.exe /S /game <ordner> [/desktop] [/force]` und `/S /uninstall`. Protokoll immer in `%TEMP%\re-nfsu-setup.log`. Versionsnummer: `uv run --no-project python -I tools/build.py --version 0.1.0`.

| Exitcode | Bedeutung |
|---|---|
| 0 | ok |
| 1 | Fehler (Meldung im Protokoll) |
| 3 | keine Spieldaten im Ordner |

Der Code 2 (unbekannte Fassung ohne `/force`) kommt nicht vor. `/force` wird angenommen, damit Aufrufe wie bei den anderen re-Projekten laufen, und hat keine Wirkung.

## Portable zip

`re-nfsu-<version>-portable.zip` holds the files of the setup in one folder, `re-nfsu/`, plus a `README.txt`: no installer, no registry entry, no admin rights. Settings, saves and log lie beside the program. `tools/build_setup.py --portable` packs it (the list is `PORTABLE` there), the workflow attaches it to every release, and `tools/release.py <version> --dry-run` builds it locally.

## Pflichtdateien

Alles, was ein Start ohne weitere Schalter wirklich öffnet: Menü und ein Rennen auf Strecke 1001 mit dem RX7.

| Datei | geöffnet von |
|---|---|
| `Global\GLOBALB.BUN` | Menü, Rennen, Autos, Strecke |
| `Global\GLOBALA.BUN` | Schriften in Menü und Rennanzeige |
| `Global\INGAMEB.BUN` | Rennanzeige |
| `FrontEnd\FrontB.lzc` | Menü, Karriere |
| `Languages\English.bin` | Texte; `language` wählt eine der neun Dateien ([manual.md](manual.md#language)), ohne die Wahl gilt die der Kopie |
| `Languages\LanguageTextures.bin` | Schriften im Menü |
| `Tracks\TRACKB1001.lzc` | Standardstrecke |
| `Tracks\STREAML1RA.BUN` | Stadt dieser Strecke |
| `Cars\RX7\GEOMETRY.BIN` | Standardauto |

`Global\GlobalB.lzc` ist nicht Pflicht: die Engine nimmt die Datei nur als Ersatz, wenn `GLOBALB.BUN` beim Laden der Stadt fehlt (`scene/city.cpp`), alle anderen Stellen brauchen `GLOBALB.BUN`.

## Entscheidungen

- **Kein Hash der Exe oder der Daten:** Die Engine führt keinen Code aus `Speed.exe` aus und greift auf keine Adressen der laufenden Exe zu, sie liest nur Datendateien. Welche Fassung der Exe daneben liegt (1.0, 1.4, mit oder ohne Kopierschutz), ist ihr egal, und eine Installation ohne `Speed.exe` reicht auch. Ein Hashvergleich würde also nur funktionierende Installationen als "unbekannt" melden. Anders bei re-sacredgold und re-silver, deshalb weicht das Setup hier vom Handbuch ab. Geprüft wird, ob die Dateien da sind, nicht ihr Inhalt: eine beschädigte Datei fällt erst beim Laden im Spiel auf.
- **Pro Benutzer statt neben das Spiel:** Die Engine schreibt `nfsu.log`, `nfsu.ini` und den Spielstand neben sich. Unter Program Files wäre das ohne Adminrechte nicht beschreibbar.
- **Manifest `asInvoker`:** Ohne Manifest hält Windows ein Programm mit "setup" im Namen für einen Installer und fragt per UAC nach Adminrechten.
- **Unsigniert:** SmartScreen warnt beim ersten Start einer heruntergeladenen Exe.
- **Icon:** `app/nfsu.ico` steckt als Ressource 1 in Engine, Launcher und Setup; Verknüpfungen und `DisplayIcon` zeigen auf die eigenen Exes.

## Testschalter

- `/testroot <ordner>`: Programm nach `<ordner>\app`, Verknüpfungen nach `<ordner>\startmenu` und `<ordner>\desktop`, der Eintrag nach `HKCU\Software\re-nfsu-test`. Nichts davon erscheint in Startmenü, Desktop oder Apps des Benutzers. `/uninstall` mit demselben `/testroot` räumt ab (der `UninstallString` des Testeintrags enthält ihn).
- `-background`, `-shot <bild.png>`, `-quit` für das Fenster: ohne Aktivierung hinter allem, keine MessageBox.

Setup und Launcher sind Programme mit Fenster, PowerShell wartet nicht von selbst auf sie. Für den Exitcode: `Start-Process -Wait -PassThru`.

Automated: `nfsu_test`, case `installer_silent_install_and_uninstall` (`tests/test_installer.cpp`) runs the built setup with `/testroot` and a game folder of stubs: exit code 3 for a folder without the game, `/S /game /desktop`, `/S /uninstall`, then the `QuietUninstallString` of the entry with a settings file that has to stay. It needs no game data and runs in the GitHub build.

## Geprüft (06.12.2026, Entwicklungsrechner, Windows 11)

- `nfsu_test`, Fälle `game_folder_*`: 11 Prüfungen, 0 Fehler (Pflichtdateien, leere Datei, Reihenfolge der Kandidaten, Registry-Wert, echtes Spielverzeichnis, Stadtdatei der Strecke 1001).
- Mit `-Version 0.1.0` gebaut: `DisplayVersion` 0.1.0, alle drei installierten Programme haben ein Icon.
- Mit `/testroot`: leerer Ordner und fehlendes `/game` geben 3, es wird nichts angelegt. Installieren mit `/desktop` gibt 0, die drei Programme sind byte-gleich mit den gebauten, beide Verknüpfungen zeigen auf den Launcher. Deinstallieren aus der installierten Kopie gibt 0: Programme, Verknüpfungen und Testeintrag weg, `nfsu.ini`, `launcher.ini` und `nfsu-career.txt` bleiben.
- Einmal echt ohne `/desktop`: installiert (0), der installierte Launcher fand den Spielordner über den Apps-Eintrag, `/S /uninstall` (0), danach weder Ordner noch Startmenü-Ordner noch Eintrag.
- Nach einer Änderung an der Engine bettet der nächste Build die neue `nfsu.exe` ein.
- Fenster mit `-background -shot` ohne und mit Spielordner aufgenommen und angesehen.
- Nicht geprüft: Knöpfe von Hand, Meldungsfenster, Eintrag in den Windows-Einstellungen, echte EA-Installation über die Registry, Start auf XP.
