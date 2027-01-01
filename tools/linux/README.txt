re-nfsu for Linux (x86_64)

A new engine for Need for Speed Underground (2003). It brings no game files:
you need the folder of your own installation (with Global, Tracks and Cars).

1. Unpack the archive to a folder you may write to, for example ~/Games/re-nfsu.
   Settings, save games and logs are kept there, beside the programs.
2. Copy the folder of your installed game to this computer, or use the one that
   Wine, Lutris or Steam's Proton made. The game's files are only read.
3. Start ./re-nfsu-launcher, choose that folder and press Play.

Without the launcher:  ./nfsu -data ~/Games/nfsu

Needed: a 64-bit system with glibc 2.28 or newer (Debian 10, Ubuntu 20.04,
Fedora 29, SteamOS 3 or later), X11 or Wayland and a graphics driver with
OpenGL 3.3 or newer. SDL2 is built into the programs. The button that opens a
folder dialog uses zenity or kdialog; without them type or paste the path.

An update: unpack the new archive over the old folder. Your settings and save
games stay.

Manual, source and bug reports: https://github.com/maluramichael/re-nfsu
Licences: LICENSE, NOTICE, THIRD_PARTY.md and SDL2-LICENSE.txt
