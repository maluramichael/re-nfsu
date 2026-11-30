# re-nfsu

Eigene Engine für Need for Speed Underground (PC, 2003) in C++ für Windows XP. Sie liest die Spieldaten einer gekauften Installation (Ordner `Cars`, `Tracks`, `FrontEnd`, `Global` usw.) und zeichnet mit Direct3D 9.

Privat (eigener Server). Keine Spieldateien, keine Exe im Repo. Das Formatwissen stammt aus [Caliko06/need-for-speed-underground-browser](https://github.com/Caliko06/need-for-speed-underground-browser) (Commit `78f6fc3`, ohne Lizenz), deshalb nie öffentlich.

- Plan und Stand: [docs/xp-build.md](docs/xp-build.md)
- Bauen: `pwsh -File tools/build.ps1` (Visual Studio 2022 mit v141_xp)
- Starten: `.local/bin/nfsu.exe -data <spielverzeichnis>` (Hauptmenü), `-mode race|track|car` für einzelne Teile, Optionen in [docs/xp-build.md](docs/xp-build.md#nfsuexe)
- Prüfen: `pwsh -File tools/validate.ps1` (alle Daten, Bericht), `pwsh -File tools/shots.ps1` (jeder Modus als Bild)
