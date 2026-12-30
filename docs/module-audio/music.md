# Modul audio: Ton über DirectSound 8: music

Part of [module-audio.md](../module-audio.md).

## Lautstärken

Fünf Gruppen (`audio::SoundGroup`): `Music`, `Effects`, `Engine`, `Speech`, `Tire`. Vorgabe je 0.9 wie im Original (Konstruktor 0x4aa200). Wirksam ist Stimme mal Gruppe mal Gesamtregler (Original: Gesamt mal Kategorie, 0x51cb70). Die sechs Regler unter OPTIONS, AUDIO (`nfsu.ini` `volume_*`) setzt `GameAudio::set_volumes`; mit Profil stehen sie und die Liedliste in dessen Datei ([spielerprofile.md](../frontend/spielerprofile.md#settings-per-profile-nfs-6426)). Der Regler des Originals für die Umgebung fällt in `Effects`, Schaltgeräusche zählen zu `Engine`, die Reifenbänke zu `Tire`, Filmton zu `Speech`.

### Level of the whole mix

NFS-6938, NFS-6942, NFS-6947. There is no factor on the whole mix. Each sound belongs to a class, and each class has a level that follows the state of the race (`RaceMix` in `audio/race_mix.h`). What is heard is voice times group times class times master. Outside a race every class is at full level, only the music steps back for speech (`MenuMix` in `audio/menu_mix.h`). Addresses are from Speed.exe 1.4 (US), levels are out of 32767.

**States.** The original has a table of twelve (0x743c98, filled by 0x536df0, 0x6c bytes each: priority, two fade times, levels of eleven classes and eight streams). The state with the highest priority holds.

| State | When | Priority | Fade in, out | Address |
|---|---|---|---|---|
| 1 drift, 2 drag, 3 any other race | the kind of the race | 1 | 1.5 s, 1.5 s | 0x51f8d1 |
| 4 tunnel | the player's car is in one | 5 | 0.1 s, 0.3 s | 0x52b752, 0x52b6e9 |
| 5 nitrous | while it burns | 10 | none, 0.5 s | 0x5279b6, 0x527954 |
| 7 special camera | the jump or crash camera shows the player's car | 50 | none, 0.2 s | 0x52c38f, 0x52c377 |
| 9 speech | a line is spoken or waits, in the menu; not with the slider of the speech at 0.2 or less | 101 | 0.25 s, 2 s | 0x51c8ce, 0x4c5593, 0x5138cb, 0x51d4bd |
| 10 high speed | fifth gear or higher for more than 6 s, above 150 mph and 6000 of 10000 revs | 11 | 5 s, 0.5 s | 0x52c200 |
| 11 standing | below 6 mph for more than 3 s, race clock above 3 s | 2 | 3 s, 3 s | 0x52c33d, 0x52c34e |

- A state that begins while a more important one holds is dropped, not kept for later (0x5368b0). High speed, standing and the camera ask again in every frame. When a state ends, the most important one left takes over, with the fade-out of the one that ended (0x536a70).
- State 7 looks at the mode of the player (`[car+0x18]+0x60`): 6 is the jump camera, 7 the crash camera (0x426930, 0x4270c1), the same numbers as `ChaseCamera::special_mode()`. In split screen there are no such cameras here, so the state never comes.
- State 9 changes only the music: 6300 of 32767. The other classes keep the level of the menu. The original only speaks in its menus, so the state never comes in a race.
- Not built: 8 (pause, here everything is silent). State 0 is the menu with its streams at full level, 6 is not used.
- Behind the pages after a race the sounds of the car are silent and the city goes on ([module-crowd.md](../module-crowd.md#after-the-race)). The levels stay those of the moment the race ended.

**Classes.** The volume is multiplied by the level of the class before it goes to the sound server (0x536c20, for hits 0x530740).

| Class | Sounds | Address |
|---|---|---|
| 1 | the player's engine and exhaust, exhaust pops, reflection in a tunnel | 0x529e7b, 0x52738c, 0x52bc50 |
| 2 | nitrous | 0x527783 |
| 3 | turbo | 0x528458 |
| 4 | tyres | 0x527d22 |
| 5 | shifting | 0x528e2f |
| 6 | wind | 0x535cfb |
| 7 | hits on walls, cars and street props (`Impacts`), water of the drum, scraping, landing, bottoming out | 0x530740, 0x5310b5, 0x5324da, 0x526f20 |
| 8 | road noise, the edge of a rough surface (`RoadEdges`) | 0x52a366, 0x52aee4 |
| 9 | rush of traffic, lamp posts, pillars (`Passing`), horns, mouths of tunnels | 0x525162, 0x533b22, 0x52b7f2 |
| 10 | engines of the opponents; no state names a level that is built here, so 0x3fe6 holds (0x536d00) | 0x5236a2 |
| streams 1, 2, 3, 4 | music, background of the city, single noises, special streams (`SpecialStreams`: blown engine, totaled car, train) | 0x53cab1, 0x53bc0c, 0x53a78f, 0x53d7b0 |

The levels of the ordinary race, a tunnel and nitrous: engine 18000, 22500, 16000; road noise 24500, 20000, 16000; hits 26500, 28500, 20500. The others are in `audio/race_mix.cpp`.

**Slider of the music.** It moves more than the music (0x5365e0). With s as its place from 0 to 1, without the main volume:

| Sounds | Times | At 0, 0.9 (default), 1 | Address |
|---|---|---|---|
| wind, road noise, background of the city, single noises | 1 - sin(s * 90 degrees) | 1, 0.012, 0 | 0x535d59, 0x52ab1f, 0x52ac80, 0x53bc16, 0x53a799 |
| first sound of a hit, rush of traffic, lamp posts, pillars | (22000 + 10767 * s) / 32767 | 0.67, 0.97, 1 | 0x53138e, 0x52558c, 0x534ce5 |

- So in an ordinary race with the default settings wind, road and city are hardly heard under the music. In drift and drag s counts as 0: they are at full level, whatever the slider says.
- Scraping, landing, the water of the drum, horns, mouths of tunnels, the edge of a rough surface and the special streams do not follow the slider.
- The original reads the sine from a table of 512 steps (0x6f7a1c), here it is calculated. The difference is below 0.004.
- Own rule: a run without music (`-showcase-nomusic`) counts as slider 0, there is nothing to make room for.

**Panning.** A mono sound keeps its power on the way from one side to the other: 0.707 on both in the middle, 1 at the side (table built at 0x6532e0, read at 0x6533c0). A stereo sound plays at full level on both.

**Sum.** The sound server adds the voices in float and cuts the sum off at 16 bits (0x65b3f0). It has no limiter. Our mixer does the same.

Own values and what is open:

- The volume of the music in a race (0.45) below its level: the volume the original starts a song with was not found. It is as loud next to the engine as before.
- Menu sounds, countdown and speech have no class here.
- The time for state 11 counts in game time. The jump camera slows it down with the game; whether the original does the same was not checked.

Measured with the script of `audio_race_mix` on macOS: 516 of 2.03 million values clipped, with the slider of the music at 0.9. The test allows one in 2000. Tests of the levels (`tests/test_race_mix_levels.cpp`): `audio_mix_levels`, `audio_mix_priorities`, `audio_mix_fades`, `audio_mix_high_speed`, `audio_mix_standing`, `audio_mix_special_camera`, `audio_mix_music_slider`, `audio_mix_classes_of_commands`, `audio_mix_menu_speech`, `audio_mix_reaches_voices`, `audio_mono_pan`.

## EA Trax

Aus Speed.exe (Adressen der eigenen Exe; Caliko06 `sound.md` Abschnitt 3 nennt um 0x10 verschobene Adressen und hält die beiden Masken vertauscht):

| Fakt | Adresse |
|---|---|
| Liste mit 26 Einträgen {Lied, Schalter}, 8 Byte je Eintrag | 0x758b48 |
| Schalter 0 "Off", 1 "Menu", 2 "Race", 3 "All" (Sprachtexte des EA-Trax-Bildschirms) | 0x4d5c40, Sprungtabelle 0x4d5cd4 |
| Vorgabe: Reihenfolge der Liedtabelle, "FE" auf Menu, "IG" auf Race | 0x4aa88d |
| Masken: 0x758920 Menü, 0x758924 Rennen, Bit = Lied + 1, aus der Liste gebaut | 0x520e90 |
| Liedwahl: von der gemerkten Stelle der Reihe nach, abgeschaltete überspringen, nach 26 Versuchen keine Musik; `[0x77a910] == 3` nimmt die Menümaske | 0x53c3a0, 0x53cbd0 |
| Sonderfall 99: ein gewähltes Lied (Probehören) | 0x53c58c |

### Play rounds, play mode and the screen

Read in Speed.exe 1.4 (US); there the list lies at 0x758b58 and the masks at 0x758930 (menu) and 0x758934 (race).

| Fact | Address |
|---|---|
| A song that starts leaves its mask, an empty mask is built again: every song that is on plays once per round | 0x53cbd0, 0x53cc6c, 0x53ccba |
| Play mode 0 SEQUENTIAL, 1 RANDOM, starts at 0 | 0x75892c, 0x520500 |
| Random choice from the same masks | 0x539847, 0x539dd0 |
| Listening to a song: the place goes on behind its number, a song in neither mask stays silent | 0x53bee0, 0x53c619, 0x53c6c1 |
| EATraxScreen: constructor, set-up of the four rows, keys | 0x4d4b10, 0x4d5970, 0x4d5420 |
| Left and right: Off, Menu, Race, All, wrapping, masks built again | 0x4d5580 |
| Up and down: other song without wrap, it is played at once | 0x4d56a0, 0x4d5da0 |
| Grab a song, put it down, move it by one place | 0x4d5d80, 0x4d5df0, 0x4d5790 |
| Switch between SEQUENTIAL and RANDOM (shoulder buttons or mouse) | 0x4d5910 |
| Mouse: arrows of the play mode, of the chosen row, scrolling, moving ([mouse.md](../frontend/mouse.md)) | 0x4d5120 |
| Back to OPTIONS, the music starts again from the list | 0x4d54bd, 0x4d4a20 |

`core/song_list` holds the choice (order, switches, play mode), `audio/playlist` picks the songs, `frontend/trax_screen` shows `EA_TRAX_Jukebox.fng`: arrows as above, C grabs a song (the next arrow moves it one place), Enter changes the play mode. `nfsu.ini` keeps it in `trax_songs` (all 26 songs in play order, `1 race, 2 off, ...`, a damaged line is ignored) and `trax_play` (`sequential` or `random`); the launcher shows both on its Sound page.

Changing the place plays the next song of the new place, restarting a race keeps the running song. Tests: `audio_playlist`, `audio_playlist_rounds`, `audio_playlist_saved`, `audio_music_player`, `options_trax_screen`, `options_trax_order`.

Assumptions: that RANDOM leads to the random choice above (the branch from the switch to it was not found), one place shared by menu and race, Enter for the play mode. Different from the original: a song already heard in this round can still be listened to. The variants of the package for a radio brand never show in the original either (see "Now playing").

### Music folder

Ours, the original has nothing like it. `music_folder` in `nfsu.ini`, `-music-folder <folder>` or the field on the Sound page of the launcher names a folder. Its MP3s take the place of the 26 songs in the menu and in races. Empty is the default: the songs of the game.

- **Files:** every `*.mp3` directly in the folder, sorted by name, read once at the start (30 files: 10 to 20 ms on a Mac). What is no MP3 is left out with a line in the log. A folder that is missing or has nothing to play leaves the songs of the game on, also with a line. A file that vanishes later is skipped.
- **Decoder:** `anvil::mp3` (dr_mp3), decoded while it plays, no codec of the system, the same on Windows XP, macOS and Linux. The file is mapped, not loaded.
- **Title and artist:** ID3v2, else ID3v1 (Latin-1, UTF-16 or UTF-8). Without a title in the tags `Artist - Title.mp3` is split, with or without a track number in front; any other name is the title.
- **Order:** always random. Every song plays once before one comes again, and none twice in a row, also not where two rounds meet. A song on All counts for menu and race together. The generator belongs to the playlist, the one of the race is not touched.
- **EA TRAX screen:** shows the files with title and artist, Off, Menu, Race and All as for the songs of the game, a new file is on All. C, Enter and the arrows for moving do nothing there, the order is random anyway. `own_songs` keeps every switch that is not All by file name (`off Loud.mp3 | race Fast.mp3`, `#`, `;`, `|` and `%` as `%23` and so on), in the profile like `trax_songs`. A file that is gone keeps its entry and has it again when it comes back.
- **Texts** (`frontend/song_text`): the fonts of the game have ASCII and Latin-1. Other Latin letters lose their accent, curly quotes and long dashes become plain ones, everything else (Cyrillic, Japanese) a `?`. A text that is too wide for its field is cut and ends in `...`. The songs of the game stay as they are.

Folder and file names are UTF-8 inside the engine, so names outside the code page of Windows work from `nfsu.ini`. On the command line Windows only hands over what its code page has. Tests: `own_music_*`, `options_trax_own_songs`.

### Titles

**Title, artist and album (V, card 3524, NFS-7653).** `audio/song_titles` holds the first three columns of the song table 0x6f4d08 (26 rows of {title, artist, album, "IG"/"FE"}, read by 0x51c7b0). The titles carry the quotes from the exe, songs 4 and 23 have no album. The language files name the songs only in the credits, without a number and partly spelled differently ("Two - Lane Blacktop"). A song of a music folder has no album: the tag reader gives title and artist only.

**Now playing.** When a song starts in a menu or a race, `frontend/song_chyron` shows title, artist and album on `Chyron.fng` (GLOBALB.BUN): 5.2 s, then script "Hide" and gone after 1 s (0x4d74c0, 0x6b6adc, 0x6b6ae0). Without sound (`-mute`, background mode) no song plays, so nothing appears.

**The radio brands never show (Speed.exe 1.4, NFS-7656).** The original has code for a popup per radio brand, and the packages `Chyron_Alpine.fng`, `Chyron_Kenwood.fng` and `Chyron_audiobahn.fng` are in GLOBALB.BUN, but the shipped game always takes the plain `Chyron.fng`:

- 0x4d76a0 picks the package by a number in the player profile at 0x758918: 1 Alpine, 2 Kenwood, 3 Audiobahn, anything else the plain one. The EA Trax screen picks its `EA_Trax_Jukebox` package by the same number (0x4d46ba, table 0x6fb6e8).
- These two places are the only ones that name the address, and both only read it. The profile starts at 0x7588b4, so the number is its field +0x64.
- The constructor of the profile sets the field to 0 (0x4aa212). After that only the profile file writes it: saving (0x4aaad0) and loading (0x4aac70) copy the block +0x38 to +0x73 as it is, so a 0 stays a 0. The save game (0x4ab120) leaves the field out.
- The audio code gets a pointer to the volumes at 0x7588ec, where the number would be +0x2c. The writes to +0x2c found in the audio and options code belong to other objects.
- No menu, car part or region sets the number. Only a profile file changed by hand could show a brand, so this engine does not build the choice.
