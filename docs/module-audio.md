# Modul audio: Ton über DirectSound 8

Paket "audio". Code unter `engine/audio/`, Tests in `tests/test_audio.cpp`, `tests/test_race_audio.cpp` und `tests/test_engine_sound.cpp`.

## Was das Modul kann

- Musik, Umgebung, Sonderströme und Sprache aus den Strombänken `SNDSTREAMS/*.ast` und `SpeechStreams/*.ast` lesen und als EA-XA dekodieren, blockweise beim Abspielen (die Musikdatei hat 133 MB und wird nur eingeblendet, nicht geladen).
- Proben aus den Soundbänken `Sound/**/*.abk` lesen (PCM 16 Bit und EA-XA) mit Schleifenpunkten. Das x86-Codemodul in jeder `.abk` wird nicht ausgeführt. The mixing rules of the engines, the wind, the hits and the tyres are read from it, see [The mixing rules in the bank](#the-mixing-rules-in-the-bank).
- Eigener Software-Mischer: beliebig viele Stimmen, jede mit eigener Abtastrate, Tonhöhe, Lautstärke und Balance, lineare Interpolation, Ausgabe 16 Bit Stereo.
- Ausgabe über DirectSound 8: ein Ringpuffer von 500 ms, ein Mischfaden füllt ihn alle 10 ms rund 100 ms vor dem Abspielzeiger. Fällt das Gerät aus, läuft das Spiel stumm weiter (`try_open_audio`).
- WAV-Schreiber zum Anhören dekodierter Ströme.
- Fahrgeräusche (Reifen, Fahrtwind, Stöße, Schleifen an der Wand, Nitro, Schalten), Countdown und Menütöne.
- Engines of the player and the opponents, eight voices per car as in the original.
- EA Trax: Liedliste mit Schalter je Lied, wie im Original der Reihe nach.
- Own MP3s from a folder instead of the songs of the game, see [Music folder](#music-folder).
- Lautstärkeregler je Gruppe Musik, Effekte, Motor, Filmton, Reifen und ein Gesamtregler.

Auf dem Entwicklungsrechner gemessen (Test `audio_device_live` mit Menülied 19 = Strom 20 und Motorschleife C0U0): DirectSound-Puffer in 3 s mit 3,32 s Ton gefüllt, keine Unterläufe, kein DirectSound-Fehler. Angehört hat es noch niemand, das steht aus. Spektrogramm des dekodierten Menülieds: `audio-menulied19-strom20-spektrogramm.png` (Takt als senkrechte Linien, Obertöne als waagrechte; Rauschen sähe gleichmäßig grau aus).

## Dateien

| Datei | Inhalt |
|---|---|
| `audio/pt_header.h` | `SoundHeader parse_pt_header(ByteView, size_t pt_offset)`, `enum class Codec` |
| `audio/ea_xa.h` | `EaXaDecoder::decode(src, offset, samples, out, stride)`, Verlauf bleibt über Aufrufe erhalten, `clipped()` |
| `audio/mapped_file.h` | `MappedFile` (RAII, nur lesend eingeblendet) |
| `audio/stream_bank.h` | `StreamBank(path)`: `stream(i)` indiziert nur bis i, `count()` die ganze Datei; `StreamDecoder(data, info)`: `read(out, frames)`, `rewind()` |
| `audio/sound_bank.h` | `SoundBank::load(path)`, `samples()`, `find_slot()`, `decode(sample)` ergibt `PcmSound` |
| `audio/mixer.h` | `PcmSource`, `SampleSource(sound, loop)`, `StreamSource(bank, index, loop)`, `Voice` (`set_volume`, `set_pan`, `set_pitch`, `stop`, `finished`), `Mixer` (`play(source, volume, group, class)`, `stop_all`, `render`, `set_master_volume`, `set_group_volume`, `set_class_level`) |
| `audio/menu_mix.h` | `MenuMix`: level of the music in the menu, lower while a line is spoken |
| `audio/race_mix.h`, `sound_class.h` | `RaceMix(race)`: `update(in, dt)`, `level(class)`, `apply(mixer)`: level of each class of sounds by the state of the race |
| `audio/device.h` | `AudioDevice(HWND, rate = 44100)`, `mixer()`, `try_open_audio(HWND)` |
| `audio/game_sounds.h` | Pfade (`music_bank_path`, `speech_bank_path`, `engine_bank_path`, ...), `song_stream_index`, `kFirstMenuSong`, `engine_family_for_car`, `race_sound_paths`, `menu_sound_paths` |
| `audio/race_sounds.h` | Welcher Ton wann: `RaceSounds::update(RaceSoundInput, dt)` ergibt `SoundCommand`s, `menu_command(MenuSound)`. Ohne Gerät und ohne Dateien |
| `audio/sound_patch.h` | `SoundPatch::load(path, class)`: mixing rules of a bank, by default its first class; `PatchState(patch, seed)`: `set(param, value)`, `tick(ms)`, `advance(seconds)`, `voices()` |
| `audio/engine_sound.h` | `EngineSound` (one car, no device), `EngineSounds(mixer, game_dir, cars)`: `update(EngineFrame, dt)`; `engine_distance_volume`, `engine_doppler`, `choose_engine_banks` |
| `audio/sound_commands.h` | What the race sounds take and give: `RaceSoundInput`, `SoundCommand`, `Bank`, `LoopChannel` |
| `audio/tyre_sounds.h`, `voice_tone.h` | `TyreSounds::update(in, dt, commands)`: how strong the tyres of each side slip, mixed by the program of the bank; a voice of a program as a `LoopTone` |
| `audio/car_side.h` | `SideWheels`, `side_place`: slip, grip and surface of both wheels of a side, and where its sounds come from |
| `audio/road_noise.h`, `turbo_sound.h`, `exhaust_pops.h`, `traffic_sounds.h` | One class per sound, each `update(in, ..., commands)`; held by `RaceSounds` |
| `audio/world_hit_sounds.h`, `impact_tone.h`, `hit_voices.h` | `WorldHitSounds::update(in, dt, commands)`: hits on walls and cars; how a hit sounds by the program of its bank; which of a few voices it gets |
| `audio/ambience.h` | `Ambience(mixer, banks, table, track, seed)`: `update(in, dt)`; `AmbienceTable::parse`, `ambience_track` |
| `audio/special_streams.h` | `SpecialStreams(mixer, bank, seed)`: `update(in)`, `voices()`: blown engine, totaled car and train |
| `audio/sound_random.h` | `SoundRandom`, `UnheardPicker` (also for the speech) |
| `audio/sfx_player.h` | `SfxPlayer(mixer, BankPaths)`: führt die Befehle aus, lädt und merkt sich die Proben |
| `audio/playlist.h` | `MusicPlaylist`: `set_list`, `mode`, `next(context)`, `previewed` |
| `audio/own_music.h` | `OwnMusic(folder)`: `songs()` with file, title and artist, `open(song)` gives a `PcmSource`; `song_from_file_name` |
| `audio/music_player.h` | `MusicPlayer(mixer, playlist, factory)`: `enter(context, volume)`, `preview`, `update`, `stop` |
| `audio/speech.h` | `SpeechTable::parse`, `SpeechPicker` (cue to stream), `SpeechPlayer(mixer, picker, bank)`: `say`, `update`, `leave_screen`, `stop` |
| `audio/wav.h` | `write_wav(path, rate, channels, samples, frames)` |
| `audio/lock.h` | `CriticalSection`, `ScopedLock` (keine SRW-Sperren: erst ab Vista) |

Fehler werfen `std::runtime_error` mit Pfad und Position. Stimmen-Einstellungen sind atomar und dürfen aus dem Hauptfaden gesetzt werden, während der Mischfaden läuft.

## Belegte Formatfakten

| Fakt | Quelle |
|---|---|
| Tonkopf "PT\0\0", danach Tags: Tag-Byte, Längenbyte (0xFF: 4-Byte-Länge folgt), Wert big-endian, 1 bis 3 Byte mit Vorzeichen; 0xFC Füllung, 0xFD/0xFE ohne Wert, 0xFF Ende | Speed.exe `SNDI_gettag` 0x659c80, `SNDI_getb` 0x65fce0 (Caliko06 Dekompilat) |
| Tags 0x80 Version, 0x82 Kanäle, 0x84 Rate (als u16), 0x85 Proben, 0x88 Datenbeginn, 0xA0 Codec; Vorgaben 22050 Hz (0x5622), 1 Kanal, Codec 10 | `SNDI_patchtohdr` 0x655b80 |
| Codec-Schalter: 8 -> Platz 1, 9 -> 0, 10 -> 2, 4 -> 3, 0x16 -> 4, 0x10 -> 5, 0x17 -> 6 in der Tabelle 0x716474 (Stride 12) | 0x6565d0, Tabelle aus dem Speicherabbild |
| Codec 10 (Platz 2: 0x6594e0/0x659740) nutzt den Dekoder 0x65fbd0 -> 0x65fad0 | Dekompilat |
| EA-XA-Rahmen: Kopfbyte (oben Faktorindex, unten Verschiebung), 14 Byte Nibbles, oberes zuerst, 28 Proben; Probe = letzte * c1 + Schritt + vorletzte * c2, in float, ohne Begrenzung des Verlaufs | 0x65fad0 |
| c1 = {0, 0.9375, 1.796875, 1.53125} (0x6eac18), c2 = {0, 0, -0.8125, -0.859375} (0x6eac28) | Speicherabbild |
| Schritttabelle 0x6eac38: 16 x 16 float, Zeile s = Nibble mit Vorzeichen * 2^(12 - s) für s = 0..12, Zeilen 13..15 null | Speicherabbild, jeder der 256 Werte gegen die Formel geprüft |
| Kopfbyte 0xEE: Rohrahmen, Verlauf aus Byte 1..2 (letzte) und 3..4 (vorletzte), dann 28 Proben, alles 16 Bit big-endian, 61 Byte | 0x65f930 |
| Nach einem Rohrahmen überschreibt das Spiel die Ausgabeproben 26 und 27 mit dem gespeicherten Verlauf (vorletzte, letzte) | 0x65fad0 direkt nach dem Aufruf von 0x65f930 |
| SCDl-Block: +8 Probenzahl (Bit 31 ausgeblendet), +0xc je Kanal u32-Offset, Kanaldaten ab +0xc + 4 * Kanäle + Offset | 0x6505f0 |
| AST: SCHl, SCCl, SCDl..., SCEl, dazwischen nur Nullfüllung; Stromzahlen Musik 27, Stereo-Umgebung 320, Mono 102, Sonderströme 33, Sprache 277; Musik 97 min | Caliko06 `docs/re/sound.md` Abschnitt 1, `tools/re/ast.py` |
| ABKC: +0x10 Modulnummer, +0x14 Dateigröße, +0x20/+0x24 Bank; BNKl: u16 Version, u16 Plätze, u32 Größe, ab +0x14 selbstrelative Offsets auf PT-Köpfe (Platz 0 leer); 106 Dateien, 94 mit Bank, 563 Proben, 8,7 min | Caliko06 `tools/re/abkbank.py`, Korrektur unten |
| Lied k ist Musikstrom k + 1, Strom 0 (30 s) außerhalb; Lieder 0..18 Rennen, 19..25 Menü | sound.md Abschnitt 3, Liedwahl 0x53c3a0, Tabelle 0x6f4d08 |
| Motorbänke `Sound/CAR_<A>/ENG_UG_<B>/C<A>U<B>_M0_ENG_MB.abk`, vier Schleifen; Familie je Fahrzeugindex (Tabelle 0x6f8100, bei Caliko06 als I markiert) | sound.md Abschnitte 1 und 4, Namensauflöser 0x521c80 |
| STRMBANK-Verzeichnis: u32 Anzahl, je Strom {1, Offset in der .ast, 0}; Sprache bei +0x1d0 | sound.md Abschnitt 6 |

## Gemessene Befunde (eigene Messung an den Spieldaten)

- Alle 759 Ströme tragen keinen Tag 0xA0 (also Codec 10, EA-XA) und Version 2. Raten: Musik und Sprache 22050 Hz, Umgebung und Sonderströme 24000 Hz.
- Je Strom ist die Summe der SCDl-Probenzahlen gleich Tag 0x85, und der Wert im SCCl gleich der Zahl der SCDl.
- Platztabelle der Bänke: Caliko06 liest ab BNKl+0x10, dann fehlt in jeder Bank die letzte Probe (469 statt 563, `SCRAPE_MB` wäre leer). Belege für +0x14: hinter dem Ende der Tabelle ab +0x10 steht in allen 94 Bänken noch ein gültiger Zeiger auf einen "PT"-Kopf, und die Probenlisten in den Modulköpfen (u32 Anzahl, je {0xff00, Platz, 0}) nennen die Plätze 1..N. Passend dazu hat das Motormodul vier Stimmketten (sound.md Abschnitt 5) und die Bank jetzt vier Schleifen.
- Bänke: 456 Proben mit Codec 8, 107 ohne Tag (EA-XA); alle einkanalig; 190 mit Schleife (Tags 0x86/0x87, 0x87 ist die letzte Probe einschließlich). Codec 8 ist little-endian: Glätte (mittlerer Probenabstand / RMS) 0,22 bei LE gegen ein Vielfaches bei BE.
- In der Musik kommen nur Faktorindizes 0..3 und Verschiebungen 0..12 vor.
- Rohrahmen 0xEE: in 71 von 204 Rohrahmen der Musik ist der gespeicherte Verlauf nicht gleich den letzten beiden Rohproben (Beispiel Block 0x30, Rahmen 2: Verlauf 171/333, Rohproben 187/336). Das Spiel gibt an Position 26/27 den Verlauf aus (siehe oben), der Dekoder ebenso; so schließt der folgende ADPCM-Rahmen ohne Sprung an.
- `Global/` enthält keine Tondaten: keine Kennung SCHl, ABKC, BNKl oder SCDl in den Dateien (nur zwei zufällige Bytefolgen "PT\0\0" in INGAMEB.BUN). Die `.lzc`-Dateien sind JDLZ-komprimiert und wurden nicht entpackt geprüft. `Sound/GLOBAL/` ist in den 106 Bänken enthalten.
- Musikverzeichnis in `Sound/STRMBANK/STRM_Music_UG0_MB.abk` liegt bei +0x1e0 (nicht +0x1d0). Beide Verzeichnisse (Musik, deutsche Sprache) stimmen mit den Positionen aus dem Chunk-Lauf überein. Der Code braucht sie nicht, der Test nutzt sie als Gegenprobe.
- Dekodierte Musik: Strom 0 ohne begrenzte Proben, L/R-Korrelation 0,993; Strom 20 zwölf begrenzte von 11,7 Mio. Proben, Korrelation 0,703, Glätte 0,22 (Rauschen läge bei etwa 1,4). Bänke: 103 begrenzte von 4,2 Mio. EA-XA-Proben.

## Tests (`tests/test_audio.cpp`)

| Fall | prüft |
|---|---|
| `audio_pt_header` | Vorgaben, Füllbyte, lange Länge, Rate über 0x7fff, abgeschnittener Kopf wirft |
| `audio_ea_xa_frames` | Nibble-Reihenfolge, Rohrahmen, Proben 26/27 = Verlauf, Verlauf wirkt im Folgerahmen, Faktorindex > 3 wirft |
| `audio_stream_banks` | Stromzahlen, lückenlose Abdeckung, Längen, SCCl, Codec, Raten, Musik 97 min, Strom 0 = 30 s |
| `audio_strmbank_directory` | STRMBANK-Verzeichnisse = SCHl-Positionen |
| `audio_music_decode` | zwei Musikströme komplett: Länge, Übersteuerung, RMS, L/R-Korrelation, Glätte |
| `audio_sound_banks` | 106 Dateien, 94 Bänke, 563 Proben, 8,7 min, Codecs, jede Probe dekodierbar, Schleifen |
| `audio_engine_loop` | C0U0-ENG-Schleifen, Mischer offline: Schleife und Strom laufen 4 s, Stopp entfernt die Stimme |
| `audio_device_live` | nur mit `NFSU_AUDIO_LIVE=1`: 3 s über DirectSound, Puffer wird gefüllt |
| `audio_group_volumes` | Regler je Gruppe und Gesamtregler |
| `audio_playlist`, `audio_music_player` | Vorgabe, Reihenfolge, Schalter, nächstes Lied, Probehören |
| `audio_song_titles`, `frontend_song_chyron` | Titel und Interpret je Lied; Einblendung auf Chyron.fng und ihre Dauer |
| `audio_tyres_*`, `audio_race_events`, `audio_race_collisions` | Befehle der Fahrgeräusche aus künstlichen Eingaben |
| `audio_menu_sounds`, `audio_menu_events` | Plätze der Menütöne; welche Taste im Menü welchen Ton verlangt |
| `audio_race_banks` | alle Bänke je Auto, Stufe und Rennart haben die benutzten Plätze |
| `audio_race_mix` | 12 s nach Drehbuch offline gemischt: Dauer, Pegel je Abschnitt, Stille danach; schreibt `.local/audio/race_sounds.wav` |
| `audio_race_drive` | Rennen ohne Fenster auf 1001 mit der Brücke der App: Countdown, Schalten, Fahrtwind, Reifen nicht dauerhaft |

`NFSU_AUDIO_EXPORT=1` schreibt Hörproben nach `.local/audio/` (Musikstrom 0 und 20, Motorschleife, Mischung).

XP-Tauglichkeit: `dumpbin /imports nfsu_test.exe` zeigt DSOUND.dll nur mit Ordinal 11 (`DirectSoundCreate8`, ab DirectX 8), sonst nur KERNEL32/USER32-Funktionen, die XP SP3 hat. Kein dxguid.lib nötig (kein `QueryInterface`).

## Lautstärken

Fünf Gruppen (`audio::SoundGroup`): `Music`, `Effects`, `Engine`, `Speech`, `Tire`. Vorgabe je 0.9 wie im Original (Konstruktor 0x4aa200). Wirksam ist Stimme mal Gruppe mal Gesamtregler (Original: Gesamt mal Kategorie, 0x51cb70). Die sechs Regler unter OPTIONS, AUDIO (`nfsu.ini` `volume_*`) setzt `GameAudio::set_volumes`; mit Profil stehen sie und die Liedliste in dessen Datei ([spielerprofile.md](frontend/spielerprofile.md#settings-per-profile-nfs-6426)). Der Regler des Originals für die Umgebung fällt in `Effects`, Schaltgeräusche zählen zu `Engine`, die Reifenbänke zu `Tire`, Filmton zu `Speech`.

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
- Behind the pages after a race the sounds of the car are silent and the city goes on ([module-crowd.md](module-crowd.md#after-the-race)). The levels stay those of the moment the race ended.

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
| Mouse: arrows of the play mode, of the chosen row, scrolling, moving ([mouse.md](frontend/mouse.md)) | 0x4d5120 |
| Back to OPTIONS, the music starts again from the list | 0x4d54bd, 0x4d4a20 |

`core/song_list` holds the choice (order, switches, play mode), `audio/playlist` picks the songs, `frontend/trax_screen` shows `EA_TRAX_Jukebox.fng`: arrows as above, C grabs a song (the next arrow moves it one place), Enter changes the play mode. `nfsu.ini` keeps it in `trax_songs` (all 26 songs in play order, `1 race, 2 off, ...`, a damaged line is ignored) and `trax_play` (`sequential` or `random`); the launcher shows both on its Sound page.

Changing the place plays the next song of the new place, restarting a race keeps the running song. Tests: `audio_playlist`, `audio_playlist_rounds`, `audio_playlist_saved`, `audio_music_player`, `options_trax_screen`, `options_trax_order`.

Assumptions: that RANDOM leads to the random choice above (the branch from the switch to it was not found), one place shared by menu and race, Enter for the play mode. Different from the original: a song already heard in this round can still be listened to. Missing: the album line, the variants of the package for the radio brand.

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

**Titel und Interpret (V, Karte 3524).** `audio/song_titles` hält die ersten zwei Spalten der Liedtabelle 0x6f4d08 (26 Einträge {Titel, Interpret, Album, "IG"/"FE"}, gelesen von 0x51c7b0). Die Titel tragen die Anführungszeichen aus der Exe. Die Sprachdateien nennen die Lieder nur im Abspann, ohne Liednummer und teils anders geschrieben ("Two - Lane Blacktop"). Das Album ist nicht übernommen.

**Einblendung.** Beginnt im Menü oder Rennen ein Lied, zeigt `frontend/song_chyron` Titel und Interpret auf `Chyron.fng` (GLOBALB.BUN): 5,2 s, dann Skript "Hide" und nach 1 s weg (0x4d74c0, 0x6b6adc, 0x6b6ae0). Das Feld für das Album bleibt leer. Ohne Ton (`-mute`, Hintergrundmodus) läuft kein Lied, also erscheint nichts. Die Varianten `Chyron_alpine/kenwood/audiobahn.fng` (Wahl des Radios, 0x4d76a0) fehlen.

## Fahr- und Menügeräusche

Weg eines Tons: `RaceSimulation` -> `app/race_sound_input.cpp` füllt `RaceSoundInput` -> `RaceSounds::update` (Zeitschritt vom Modus) -> `SoundCommand` -> `SfxPlayer` -> `Mixer`. Menü: `FrontEndFlow::take_ui_sounds` -> `GameAudio::menu_sound`.

Die Zuordnung Klasse zu Bank folgt daraus, dass der Klassenname im Modul steht (`FX_SKID`, `FX_WIND`, `FX_NITROUS_01`, `FX_SHIFTING_01`, `IMPACT_WORLD`, `SCRAPE_WORLD`, `PlayCommonSample`). Welche Probe ein Modul bei welchen Werten spielt, steht in seinem Knotengraph; read so far for the engine banks, the wind, the hits, the tyres, the scraping, the turbo and the road.

| Ton | Belegt | Annahme |
|---|---|---|
| Menü | FE_COMMON, Probe 0 hoch, 1 runter, 2 links, 3 rechts, 4 Auswahl, 5 zurück, 10 Meldungsfenster (`FEScreenSound_MapEventDefault` 0x4ccd20, `PlayUISoundFX` 0x51c770, Ereignisnamen `FE_SOUND_*` 0x6f8a48); Probe k auf Platz k + 1 (Probenliste) | Lautstärke 0.8; Bildschirme mit eigener Tonzeile (Garage, Karte) klingen wie die übrigen |
| Tyres | Banks `SKID_PAV` and `SKIDS_DRIFT`, class `FX_SKID` | see [Tyres](#tyres) |
| Fahrtwind | Bank `WIND_00` | nichts, siehe [Springs, tunnels, passing objects, wind](#springs-tunnels-passing-objects-wind) |
| Hits on walls and cars | Bank `IMPACT`, class `IMPACT_WORLD`, places 35 to 38 and 39 to 41 | see [Hits on walls and cars](#hits-on-walls-and-cars) |
| Scraping along a wall | Bank `SCRAPE`, class `SCRAPE_WORLD`, place 1 | see [Scraping along walls](#scraping-along-walls) |
| Nitro | Bank `Nitrous_00` bis Stufe 1, sonst `_01` (0x6f7fc4); Start und Ende folgen dem Brennen (0x5278e0); volume from the record of the car (CarTypeInfo+0x9c0, +0x06, 0x52776e) by its engine level (0x527220) | Platz 1 Schleife, 3 Zünden, 2 Ende |
| Schalten | `FX_SHIFTING_01` mit Index 1 beim Auskuppeln (0x528d70), 0 beim Einkuppeln (0x528f80); Namen `SHIFTING_SML/MED/MED/LRG` je Stufe (0x6f7fec) | Widerspruch offen: laut sound.md Abschnitt 4 wird die Klasse 0xa (Schaltbank) nie angefordert und die Schalttöne kommen aus der Motorbank; `FX_SHIFTING_01` steht aber nur in den `SHIFTING`-Bänken, deshalb werden diese gespielt. Index k auf Platz k + 1. Volume 21000 (0x6f4ef8) |
| Countdown | nichts gefunden: weder die Rennanzeige (0x4a8020) noch der Kamerawechsel (0x47ee50) noch der Rennzustand (0x434b50) rufen einen Ton | Menüton "hoch" für 3, 2, 1 und "Auswahl" für LOS |
| Motor | see [Engine sound](#engine-sound) | |

## Tyres

NFS-6937. `TyreSounds` (`engine/audio/tyre_sounds.*`), constants of Speed.exe 1.4 (US) from 0x52d010 and the tables 0x6b64b8 to 0x6b65b8.

The bank is `SKID_PAV` in a race and `SKIDS_DRIFT` in a drift race, from tyre level 2 on the one with a "2" (names 0x6f7f88). The class is `FX_SKID`. The left and the right side of the car each have an instance of the program, with one loop per sample.

| What the program gets | From |
|---|---|
| Wheelspin 0..1024 | slip along the wheel when it turns too fast, sum of both wheels of the side, mean of five frames |
| Slide 0..1024 | share of the grip in use above a limit for 0.15 s (drift 0.12 s), times the angle between nose and way and how much of the way goes sideways. The side the car slides to gets the full value, the other one half |
| Braking 0..1023 | slip across the wheel while the wheel is held, and driving backwards in a slide; only while a brake is pressed by more than 0.15 |
| Angle in degrees, speed in mph | the car |
| Volume | distance (0x6f4420: silent at 90 m in front, 80 m beside, 60 m behind). On the loose surfaces 8, 9, 14, 15 and 22 it is 0.35 of it (0x527f1c), once both wheels of the side are on it (0x52ce40) |
| Direction, drift race yes or no | place of the side, kind of race |

What comes out of it, from the player's files (`audio_tyre_samples`): place 1 sounds for wheelspin, 2 for braking. The slide starts at place 3 and moves to 4 as it gets stronger, in a drift race on to 5. At rest there is no slide sound, up to walking pace it is faint.

A wheel only slips in these numbers while its tyre slides, as in the original, so there is no dead zone. Tyre level 2 and 3 are heard from a lower share of the grip on (0.29 instead of 0.55).

The two sounds sit 10 m left and right of the car's centre of mass (0x6f8154, 0x52db90), and so do those of the road. The brake is taken from the pedal and the handbrake of the player.

Tests: `audio_tyres_*`, `audio_tyre_samples`, `audio_tyre_pitch` (`tests/test_tyre_sounds.cpp`), the nodes `audio_patch_*` (`tests/test_sound_modules.cpp`), damaged files `broken_engine_sounds`.

## Engine sound

NFS-6432. Every car plays two banks at once, `ENG` (engine) and `EXH` (exhaust) of its family and engine level, each with four loops. Addresses are from Speed.exe 1.4 (US).

Way of a sound: `RaceSimulation` -> `fill_engine_frame` in `app/race_sound_input.cpp` -> `EngineSounds::update` -> `EngineSound` per car (what the engine does) -> `PatchState` per bank (what the four voices do) -> `Mixer`.

### The mixing rules in the bank

The module in front of the samples is a list of node calls with copies between them, without a branch or loop. `SoundPatch` reads it as a wiring list and refuses anything else; it is never executed. Constants and curves are read from the player's file at run time, no table is in this repository.

| Part of the file | Place |
|---|---|
| Size of the module | +0x18 |
| Number of programs | +0x0a |
| Descriptor of the first program, the others follow it | +0x1c |
| In a descriptor: start of the program, template of an instance, its size (both with 0x18 bytes for the sound server in front of the cells, 0x64dc20) | +0x28, +0x2c, +0x30 |
| Classes: count, then per class the place of its descriptor (+4), the place of its name (behind 4 bytes) and a kind | +0x38 |
| List of the calls: count, offsets of the operands; the operand is an index into the node table 0x6e9ae8 | +0x30 |
| List of all cells that hold an address in the module | +0x34 |

A bank can hold several programs. `IMPACT` has two: first `IMPACT_SMOKABLE` (street props), then `IMPACT_WORLD`. The program is therefore chosen by the name of the class. In `ROADNOISE_00` both programs listen to the same class: a call goes to every program of its class (0x64bb20), and a parameter decides which of them stays. `SoundPatch::load` takes the number of the program for that.

Besides node calls and copies the programs of the tyres and the turbo have a few instructions of their own: a product of two cells, and the greater or the lesser of two values. The one jump in them only skips the copy that belongs to this comparison, so the program stays a list. Another instruction, only in `IMPACT`, sets the low byte of a cell to 0. The cell is 1 in a fresh instance and is the trigger of a random number. So it is a **start flag**: it holds for the first run of a sound, and the random pitch is drawn once.

| Node | Address | Does |
|---|---|---|
| 1 parameters | 0x64c660 | 4/5 engine speed 0..1024, 6/7 load 0..1024, 8/9 volume, 18 pitch (engine/exhaust) |
| 15 curve | 0x64cdd0 | reads a table with linear steps between its values |
| 17 select, 25 quotient, 31 difference, 35 product | 0x64cf90, 0x64d120, 0x64db50, 0x64d0b0 | integer arithmetic |
| 29 ramp | 0x64da70 | moves to its target within a given time (engine 150 ms, wind 200 ms) |
| 27 voice | 0x64d860 | sample, on or off, pitch (0x1000 = as recorded), volume (0..0x7fff, linear), 0x64d160 and 0x64d1e0. Its sample is chosen when it starts. One without a loop ends by itself, then the node gives 0. If asked to, it tells how many ms are left and played (0x64d730) |
| 0 released | 0x64c650 | 1 once when the game lets go of the sound (0x64dbb0), else 0 (`PatchState::release`, only used by the road noise so far, the others are held or cut) |
| 4 end | 0x64c690 | ends the instance as soon as its input is not 0 (`PatchState::ended`, the owner drops the sound). The engine banks end when family and level are not theirs, which our engines never tell them |
| 8 shuffle | 0x64ca80 | each trigger deals the next of a list of values in random order: none comes again before all have come, and never the same one twice in a row |
| 11 timer | 0x64cbd0 | 1 once, a given time after its start flag was cleared |
| 13 any of | 0x64cc60 | 1 if one of its inputs is not 0 |
| 16 delay | 0x64cef0 | gives its input as it was a given time ago, from a ring of past values |
| 30 capped sum | 0x64db20 | sum of any number of inputs up to a limit |
| 6 counter | 0x64ca00 | each trigger moves it by a step, round at both ends of its range |
| 7 random | 0x64ca50 | each trigger draws a new number from a range, until then the last one stays |
| 10 window | 0x64cb90 | 1 once when its input comes into a range, armed again in a second range |
| 12 latch | 0x64cc20 | has a list of triggers with a value for each. The first trigger that is set puts its value in, and it stays until the next one |
| 21 product, 22 sum | 0x64d070, 0x64d0d0 | of any number of inputs, the product with a scale |
| 28 wave | 0x64d960 | sine, square, saw or triangle with a length in ms. The engine wires a sine whose height stays 0, the drift banks of the tyres one that is heard |

What comes out of it, the same in all 32 banks:

- Places 1 and 2 are the engine **coasting** (overrun), 3 and 4 **under load**. The load fades between the two pairs along a cosine. The volume of each side follows its own curve over the engine speed.
- Within a pair the odd place plays the low speeds, **idle** included, the even place the **high revs**; the change between them is a curve over the engine speed.
- One pitch curve moves all four. The recording for high revs plays at half the pitch. C0U0 goes from 0.17 to 5.1 times the recorded pitch, C1U3 from 0.22 to 3.0.
- A voice whose volume is 0 is switched off and starts from its beginning later.

The sound server evaluates the nodes every 10 to 100 ms (0x651edf); here every 10 ms.

### What the engine does

`EngineSoundInfo` in `assets/car_parts.h`: 0x64 bytes per engine level in CarTypeInfo from +0x9c0 (0x526420). Speeds are 1/10000 of the highest engine speed. The original steps once per frame, here in fixed steps of 1/60 s.

| Rule | Address |
|---|---|
| Engine speed, throttle and torque of the car | 0x52c3f0 |
| Load is the mean of the throttle over ten frames | 0x527080, 0x584270 |
| Upshift (from 3000 on): load cut within 50 ms, speed falls, then starts above the real speed and joins it, with a push in volume | 0x526af0, 0x5292b0, 0x529530 |
| Downshift: speed falls, blip above the real speed with full load, falls again, joins the real speed; 0.7 times as long in first gear | 0x5293e0, 0x529530, 0x529a00 |
| Shapes of these movements: linear, slow start, slow end | 0x532670, 0x5326f0 |
| Volume: engine and exhaust fade against each other with the angle between camera and car, fixed value in the hood view | 0x529cd0, 0x52c140, 0x52e8c0 |
| Build-up: from 50 % of the highest speed (60 % from third gear on) both volumes grow under load, faster in low gears, and fall on the overrun | 0x529ea0, 0x529f50, 0x529fb0, 0x52a040 |
| Mixer category and distance | 0x526aa0 |

Opponents follow the same rules with these differences: load is 0 or 100, with half a second before it changes (0x523b30, 0x523c30); the engine speed is held for the first 300 ms of a shift (0x523990, 0x523a70); the angle is fixed (0x523560); their pitch gets a step of 500 out of 2000 per car, so that equal cars differ (0x5234c0), and the Doppler effect (0x52f030). They are heard up to 150 m ahead, 120 m to the side and 100 m behind (preset 0x6f4260, curve 0x52e26c, mix of the directions 0x52e380). The game keeps the engine of the player and one more in memory; opponents with another engine take turns with the two (0x51dec0, 0x523e00).

### Assumptions

- Distance and direction of an opponent are taken from the camera, its speed for the Doppler effect from the player's car. Which of the two points the original uses for the distance is not certain.
- The second engine in memory is the first other family among the opponents, with its highest level.
- The build-up is also applied to the opponents.
- Own values: width of the panning, limit of the Doppler speed.
- Nobody has compared it with a recording of the original yet.

Tests (`tests/test_engine_sound.cpp`): `audio_engine_patch_curves` (volume and pitch over engine speed and load in all 32 banks), `audio_engine_patch_values` (curve ends of C0U0, fade-in), `audio_engine_patch_damaged`, `audio_engine_shift`, `audio_engine_volume`, `audio_engine_distance`, `audio_engine_run_up` (24 s through the gears, writes `audio/engine_run_up.wav` next to the test program's folder), `audio_engine_opponents`.

## Revs before the start

NFS-6964. `StartRevs` (`engine/audio/start_revs.*`), one per computer car, laid over the engine state in `RaceSession::rev_engines`. Only the sound changes, the cars and the simulation idle on. Races between games have none.

What the original does (Speed.exe 1.4 US, 0x524240, only in the class of the computer's cars):

- It runs in the start scene and in the countdown. Engine speed and load follow one of two recorded swells, drawn at random each time.
- A swell lasts 4 or 6 s and has two or three blips. The needle goes from idle almost to the limit in well under a second, falls about half as fast or slower, is caught between a third and two thirds, rises again and in the end falls to idle. The load is near full while it rises and about a quarter while it falls.
- Between two swells the car idles for 0.5 to 1.8 s, later in the wait down to a third of that.
- One second before GO speed and load are led back to those of the car, by 300 of 10000 and 10 of 100 per frame.

Here the swells are not copied. Each is drawn anew: two or three blips, one of them to the top, the heights and the valleys at random within the limits in `start_revs.cpp`. Own rule: the first swell begins after a random part of a pause, in the original all cars begin in the same frame. The 60 frames per second behind the last step are a guess.

Tests: `audio_start_revs`, `audio_start_revs_heard` (`tests/test_start_revs.cpp`).

## Road, turbo, exhaust, traffic

NFS-6433. Addresses are from Speed.exe 1.4 (US). All of it goes the same way as the driving sounds: `fill_sound_scene` in `app/race_sound_input.cpp` -> `RaceSounds::update` -> `SfxPlayer`. The random numbers are the sounds' own (`audio/sound_random.h`), a race runs bit for bit the same with and without them.

| Sound | Bank and places | Trigger | Address | Code |
|---|---|---|---|---|
| Road noise | `ROADNOISE_00`, 5 to 12 loops, 13 to 16 stones on dirt | a wheel of that side is on the ground; the surface picks the loop, left and right apart, see [Road noise](#road-noise) | 0x52a890, 0x52cea0 | `road_noise.*` |
| Road transition | `ROADNOISE_00`, 1 and 2 onto and off surface 11 or 16, 3 and 4 onto surface 14 | the surface under a side changes while one of its wheels is on the ground. Leaving 11 or 16 comes before what lies ahead | 0x52adf0, 0x52cf20, 0x52a9c8 | `road_noise.*` |
| Turbo whistle | `TURBO_00` to `_02` by turbo level, plain or variant A to C by its brand, 1 loop | boost pressure, only with a turbo curve above 0. One second at its limit, then it falls to 59 % within two | 0x46ccc0 (pressure), 0x528830, names 0x6f8090 | `turbo_sound.*` |
| Blow-off | 2, above 75 % pressure 3 or 4 | the pressure falls by more than 0.2 per frame, mean of three frames | 0x528b60, 0x528470 | `turbo_sound.*` |
| Exhaust pops | `Sparkchatter_00` for engine level 0 and 1, `_01` above, 1 to 5 in turn | throttle below 30 % and engine speed above 2000 of 10000: first after 0.25 to 1.7 s, then every 0.05 to 1.5 s, shorter at low speed. Silent below 3000 | 0x527480 | `exhaust_pops.*` |
| Passing traffic | `ENV_COMMON`, 1 to 3 at random | a traffic car within 5 m and more than 25 m/s between the two, once in 3 s per car | 0x525480 | `traffic_sounds.*` |
| Horn | `ENV_COMMON`, 6 or 7, trucks and buses 8 | player faster than 25 m/s, an oncoming car within 30 m that has the player ahead of it: chance 30 %, certain after 5 s without a horn. 1.2 to 4 s long | 0x5251e0, 0x524bb0, 0x524f30, 0x524940 | `traffic_sounds.*` |

**Turbo** (NFS-6943). Sample, volume and pitch of whistle and blow-off come from the program in the bank, class `FX_TURBO_01` (0x6f81b0), started by 0x525aa0. What it is told:

| Parameter | Whistle | Blow-off |
|---|---|---|
| 0 kind | 0 | 1; above 75 % pressure 2 or 3, which mean the same to the program (0x52853d) |
| 1 volume 0..0x7fff | share of the pressure times the record at +0x00, after a second at the limit less along a cosine (0x528a18) | share of the pressure times the record at +0x02 (0x5284f5) |
| 2 pressure | share times 1024 (0x528ad2) | always 0xfff (0x528c07) |
| 3 direction | the car, seen from the camera (car +0x6c) | the same |
| 4 engine side 0..1024 | the angle between camera and car as for the engine (car +0x2ac, 0x52c140), `engine_side` in `audio/hearing.h` | the same |
| 5 engine speed 0..10000 | car +0x1f1c | the same |

The record is `TurboSoundInfo` (CarTypeInfo +0x9c0 + turbo level * 0x64), +0x10 is the pressure at which the whistle is at its loudest. Both volumes also fall with the distance to the camera (0x5283f0, preset 0x6f42d0): full up to 1 m, silent at 25 m ahead and behind and at 15 m beside. The whistle is told anew all the time, a blow-off once when it starts.

What comes out of it, the same in all three banks (`audio_turbo_samples`): place 1 whistles, louder with the pressure and the engine speed and higher with both. Place 2 is the blow-off, 3 or 4 the hard one: the program draws one of the two when it starts. The pitch of a blow-off rises with the engine speed. All of them are quieter when the front of the car faces the camera.

**Variant of the turbo bank** (NFS-6957). The brand of the turbo picks it. The shop offers five brands for each turbo level (FrontB chunk 0x34a0a, records of 16 bytes: path, level, number, count of brands, brands). Buying one writes a number into the car (0x50bce3 in the career, 0x50be93 outside of it; the byte is +0x0c of the saved car and +0x425 of RideInfo). The race limits it to 0 to 3 (0x51e2f3) and takes it as the row of the name table 0x6f8090, the turbo level is the column (0x521de9). In re-nfsu the brand is chosen on the page of the shop ([module-garage.md](module-garage.md#brands-of-a-performance-part)), `Career::turbo_brand` keeps it.

| Brand (text `BRAND_NN`) | Number | Bank of level 1 |
|---|---|---|
| none, 6 | -1, 0 | `TURBO_00` |
| 20 | 1 | `TURBO_00A` |
| 22 | 2 | `TURBO_00B` |
| 46 | 3 | `TURBO_00C` |
| 50 | 4 | `TURBO_00C` |

The banks with a D lie in the game folder, but the table has no name for them: they are never played.

**End of a blow-off** (NFS-6957). The next one can only come when the sample has ended (0x528bc1, 0x528610) and the engine pulls again. The program sets the pitch when the sample starts and leaves it, so it sounds for its recorded length divided by that pitch.

**Headlight flash** (0x44c2e0, 0x429100, 0x429190): the original works out the times of a flash, but nothing of it can be seen or heard in 1.4. Its result, car+0x855, is read only by `Car::LightsOnForDraw` 0x5693b0 for the flares (0x56d8d0). Traffic returns 1 there without looking at it, and for racers the light is already at 1.0, where it is cut off. The horn of this path seems to go to an empty function (the call goes through the driver's table, which was not read). So there is nothing to build.

Assumptions:

- A turbo nobody chose a brand for counts as the brand that stands first on the page, 22, so it plays variant B. That is a turbo from a save before NFS-6962, one of the levels of the quick race, and one of `-tune`. The original leaves such a car at -1, the plain bank.
- The horn uses the reach and Doppler effect of the opponents' engines, the passing sound keeps the direction it started with.

### Road noise

NFS-6944. The surface of a side is the last one that both of its wheels stood on (0x52ce40). When it changes, the loop so far is let go and a new one starts.

Both programs of `ROADNOISE_00` get every call. The first one plays single sounds and ends at once in mode 0, the second one plays loops and fades out within 150 ms in mode 1. We start only the one that stays.

| Parameter | Value | Address |
|---|---|---|
| 0 sample | loops: 0 to 7, place 5 to 12. Transitions: 0 to 3, place 1 to 4 | 0x52b18d, 0x5247ad |
| 1 volume | 0..0x7fff, see below | 0x52ab78, 0x5247c6 |
| 2 pitch | 0..0x1fff, 0x1000 = as recorded | 0x52ab96, 0x5247e0 |
| 3 direction | a point 10 m beside the car | 0x52abb6, 0x5247fa |
| 4 mode | 0 a loop, 1 a single sound | 0x52b1a6, 0x52480f |
| 5 dirt | 1 on surface 8 or 9, else 0 | 0x52adb4 |

| What | Curve | Address |
|---|---|---|
| Volume of a loop | over speed: 0 at rest, 28000 at 60 mph, 32500 at 100, 24500 at 150, 18000 at 175 | 0x705818 |
| | times 1 + 0.01 per m/s of slip of the side, at most 1.15 | 0x6b6490, 0x6b6498 |
| | times 1 + 0.1 * mean share of the grip in use. Only on the left: on the right the original leaves the grip out and always takes 1.1 | 0x6b649c, 0x52d956 |
| | at most 32000, times the volume of the loop, in the hood camera times 8000 / 32768 | 0x6ccc78, 0x6f4ea8, 0x52ab3d |
| Pitch of a loop | from 1500 at rest to 4500 at 100 mph | 0x6b64b0, 0x6b64b4 |
| | times 1 + 0.01 per m/s of slip, at most 1.2, times 1 + 0.15 * mean share of the grip in use, at most 6000 | 0x6b64a0 to 0x6b64ac, 0x6ccbfc |
| Volume of a transition | 12000 for places 1 and 2, 24500 for 3 and 4, times 20000 / 32768 up to 12 mph, rising to full at 60 | 0x52ae60, 0x70589c |
| Pitch of a transition | 3600 up to 12 mph, 4400 from 60 on | 0x7058b8 |
| Distance of a running transition | full up to 20 m, silent from 90 m ahead, 80 m to the sides, 60 m behind, from the camera to the point beside the car | 0x6f4490 |

A transition sounds to the end of its sample. While it does, only its volume changes with that distance, pitch and direction stay as they began (0x52a890). A side holds one transition, a new one replaces it. The loops do not get quieter with the distance.

What the second program does with it (`audio_road_samples`, `audio_road_dirt`): a loop fades in and out within 150 ms. The direction shifts its pitch a little, so that the same loop left and right does not sound like one. On dirt two more voices take turns with stones: a random one of places 13 to 16, a little higher or lower each time, and the next one begins before the last one is over. Surface 9 has no loop (0x52cea0), so only surface 8 has stones.

If both sides are on the same asphalt, the second one to come onto it takes place 11 instead of 10.

A side can change its surface twice within the fade of 150 ms, so it keeps up to two loops that fade out beside the current one. On the courses driven by the autopilot (one race each) this happened 0 to 16 times, most on course 1002, never more than two at once.

Tests (`tests/test_road_noise.cpp`): `audio_road_*`, damaged files `broken_engine_sounds`.

## Street props

NFS-6929, `engine/audio/prop_hit_sounds.*`. Addresses are from Speed.exe 1.4 (US). `StreetProps::collide` -> `RaceSimulation::take_prop_hits` -> `fill_sound_input` -> `RaceSounds::update`.

| Rule | Address |
|---|---|
| Bank `IMPACT`, class `IMPACT_SMOKABLE`, places 1 to 29. The kind of the prop chooses one to three samples, which take turns, beginning with the second | 0x52f7b0 |
| Signs of metal, parking meters, small and big metal parts and props without a kind sound the same, and so do signs of wood, market stalls and sandwich boards | 0x52f7b0 |
| Strength: the speed the first impulse gives the prop, 21 m/s and more is full. A prop that holds gets none and stays silent | 0x531670, 0x595170 |
| One sound per contact of a car and a prop. It ends after 0.3 s without a push | 0x530240, 0x7000d8 |
| Hits of the player always sound, others from strength 10 of 127 on, and none while the prop still sounds | 0x5314e0 |
| Volume 28500 of 32767, five voices: hits of the player first, then the nearest | 0x6f4f24, 0x52fb60 |
| The first hit that knocks a water drum loose also starts place 4 of `ROADNOISE_00` (class `FX_ROADNOISE`, index 3, mode 1 as for the road transitions), once per drum | 0x532440, call 0x53259b, class 0x6f81b8 |
| Its volume: 22000 of 32767, times 16000 at 15 mph rising to 32767 at 60 mph of the car. Side and volume stay as at the start: the function for changing them (0x5322b0) stands in the class's table, no call to it was found | 0x6f4f2c, ramp 0x736750 |
| Distance: full up to 10 m, silent at 60 m ahead and behind; 8 and 35 m at the side | 0x6f4810 |

The curves from strength to volume, pitch and fade-in stand in the bank and are read from there, as for the engines. A weak hit fades in within up to 167 ms and sounds higher, a hard one starts at once. The pitch also varies at random by up to 150 of 4096 either way. Its program is described under [The mixing rules in the bank](#the-mixing-rules-in-the-bank).

Own value: one second for how long a prop counts as sounding. The original asks the voice. Nobody has compared it with a recording of the original yet.

## Springs, tunnels, passing objects, wind

NFS-6493. Addresses are from Speed.exe 1.4 (US). They sound for the player's car only and take the same way as the sounds above. The random numbers come from `audio/sound_random.h` as well.

| Sound | Bank and places | Trigger | Address | Code |
|---|---|---|---|---|
| Landing | `IMPACT` 42 | both front wheels are back on the ground after more than 0.1 s with all four in the air. Strength 40 to 100 % by how far the front springs are pressed | 0x526db0, 0x526b50, ramp 0x7058f0 | `suspension_sounds.*` |
| Bottoming out | `IMPACT` 30 to 32 at random | three or four wheels on the ground and the impulse of the bump stops in this frame is above the lower limit of the surface (row 4 of the surface effects). Full strength at the upper limit | 0x428bde, 0x526c70 | `suspension_sounds.*` |
| Tunnel, reflection | the player's `EXH` bank a second time | the car is in a zone of type 5 (not on a road above it). Rises within 0.5 s, ends at once outside. Engine speed is the mean of three frames, always under full load, pitch 300 lower. It comes from behind and from the side of the nearer wall | 0x52b2d0, 0x52b500, 0x52b690, 0x52bc50, walls 0x443e00 | `tunnel.*`, `EngineSounds::reflect` |
| Tunnel, rush along the walls | `ENV_COMMON` 12 on the way in, 13 on the way out | crossing the mouth of a tunnel with mark 1 (zone +0x7c) at 45 mph or more and not sliding (cosine 0.8). Slower or sliding, it fades | 0x52b760, 0x52b8c0, 0x52bb90, 0x52ba50 | `tunnel_rush.*` |
| Lamp post | `ENV_COMMON` 1 to 5 at random | the car enters the sphere of a lamp post faster than 18 m/s. Louder up to 40 m/s, pitch by speed, the side follows the post | 0x4281e0, 0x526320, 0x534df0, 0x534c50 | `passing_objects.*` |
| Pillar | `ENV_COMMON` 9 | the same with the sphere of a pillar | 0x535190 | `passing_objects.*` |
| Wind | `WIND_00` 1 to 3, blended by speed, on two sides | always: one point left and one right of the car. With speed they come closer (65 to 14 m) and move from ahead to the side. Outside the hood view a third as loud | 0x535710, 0x535c90 | `wind_noise.*` |
| Wind at a crossing | the same loops | the car enters the sphere of a crossing (radius above 14 m) at 18.8 m/s or more: the two points stay behind while the car drives on, then return to it | 0x535e90 | `wind_noise.*` |

The lamp posts, pillars and crossings are places in the track file: chunk 0x36003 inside 0x80036000 of `TRACKB<id>.lzc`, rows of 32 bytes from the next 16 byte border on, kind 0x10007 (`assets/sound_spheres.*`). Track 1001 has 266 lamp posts, 17 pillars and 70 crossings. Two samples of one kind can sound at once, and a post does not sound again until another one took its voice.

### What the banks do with speed and strength

**Wind** (`FX_WIND`). The game hands over volume and direction for each side and the speed as 0 to 1040 (0x535710, scale 0x6ccbf4, limit 0x535c90). The program has six voices, the three samples for each side:

- Three curves over the speed give the volume of the three samples, each follows within 200 ms. Measured from the bank with `audio_wind_samples`:

| Speed | Sounding samples |
|---|---|
| 10 m/s | 1 |
| 20 m/s | 1, with half as much of 2 |
| 40 m/s | 2, with half as much of 3 |
| 58 m/s | 3 |

- Another curve raises the pitch with the speed. The left side is a little lower than the right one.
- Each side swells and fades on its own between half and full volume, with a new random target every 350 ms (nodes 28, 10, 7 and 29). The pitch wavers along a short curve that node 6 steps through.
- **Node 12 does not choose the samples.** Its only trigger is the release of the sound. While the wind blows it gives 0 and the speed alone counts; after the release it would put in a fixed speed of 1000.

**Hits** (`IMPACT_WORLD`, from 0x5259e0). The game hands over a fixed volume (landing 29500, bottoming out 25000, 0x6f4ed0 and 0x6f4ec8), the index of the sample (12, or 0 to 2) and the strength as 0 to 127. The strength does two things:

- Volume by a curve that rises steeply: 40 % of the strength is already 61 % of the volume.
- Pitch by a second curve: soft hits sound higher, hard ones lower, by up to a sixth. A random part of 150 up or down (4096 is the recorded pitch) is drawn once at the start.

A bank that cannot be read leaves its sound silent, with a line in the log.

### Notes

Tunnel zones without the mark, such as those of track 1001, only reflect. With two players in split screen there are no tunnel sounds (0x52b2d0).

Assumptions:

- Index k of a class is place k + 1 of its bank, as for the other sounds.
- Left and right of the reflection: louder towards the nearer wall. Only the angle was read, not the sign.
- In the original the reflection's volume is taken from one of two fields by camera view; that they are engine (hood view) and exhaust (outside) is likely, not proven.
- The points of the wind at a crossing move by one millisecond's step per frame in the original. Here this is a fixed share for 60 frames per second.

Tests (`tests/test_place_sounds.cpp`): `audio_landing`, `audio_bottom_out`, `audio_tunnel_place`, `audio_tunnel_rush`, `audio_tunnel_reflection` (real bank, mixed offline), `audio_passing_objects`, `audio_wind_noise`, `audio_places_paused`, `audio_places_on_track`, `audio_places_from_race`. `audio_race_mix` names each of these sounds with its trigger. The programs of the banks (`tests/test_sound_modules.cpp`): `audio_patch_nodes`, `audio_patch_flag`, `audio_patch_first_parameter`, `audio_patch_refused` on made-up modules, `audio_wind_samples`, `audio_wind_gusts`, `audio_impact_strength`, `audio_wind_and_impact_damaged` with the player's banks.

### Hits on walls and cars

NFS-6935. Code: `audio/world_hit_sounds`, filled by `app/hit_sound_input` from the contacts the simulation already collects for the sparks. Addresses are from Speed.exe 1.4 (US).

A contact (0x465830) gets one of three classes of sound by the two bodies in it (0x530100): street prop, car against car, everything else (wall). It starts its sound with the first impulse (0x531350).

**The sample depends on the side of the car, not on the strength.** Samples are taken in turn, the counter moves on before it plays.

| Hit | Samples | Places | Volume (0x6f4f08) | Full strength at |
|---|---|---|---|---|
| wall, nose or tail | 9 to 11 | 39 to 41 | 32767 | 51 t*m/s |
| wall, side | 5 to 8 | 35 to 38 | 22000 | 39 t*m/s |
| car, nose or tail | 9 to 11 | 39 to 41 | 32767 | 36 t*m/s |
| car, side | 5 to 8 | 35 to 38 | 22500 | 3 t*m/s |

- **Which side, wall** (0x531dd0, sample 0x531f60): the angle between the car's forward direction and the impulse. A cosine above 0.707 is nose or tail.
- **Which side, car** (0x531ac0, sample 0x531d10): a hit on the side needs two cars that point the same or the opposite way (cosine above 0.707) and a contact that is not in front of or behind both of them (cosine 0.8 from the centre of a car).
- **Strength** (0x530f80): the impulse divided by the last column, 0 to 1, handed to the program of the bank as 0 to 127. The last column is 3 (0x6b642c, 0x6b644c) times a factor per side (0x6b6450). Volume and pitch follow from the program, see [Hits](#springs-tunnels-passing-objects-wind).
- **There is no threshold.** A weak hit is only quiet.
- **Repeats**: a contact sounds once and ends 0.3 s after its last impulse (0x530a50, 0x7000d8). A new contact with a wall is silent while the car still rubs along one with nearly the same direction (cosine above 0.8, 0x531ff0).
- **Distance**: full up to 10 m, silent at 80 m in front and at 30 m beside and behind (0x6f47a0). Hits of opponents and traffic are heard too.
- **Voices**: five (0x6f7e94). The player's own hits come first, then the nearest (0x52fb60).

The original also knows hits on the roof (samples 5 to 8) and on the ground (samples 0 to 2, 0x531f60). Our walls push sideways only, so they do not occur here.

Assumptions and own values:

- The simulation does not name the cars of a contact. The nearest ones to its point are taken.
- The direction at a wall comes from the wall polygon nearest to the point, with the friction of the contact formula.
- In the original every wall polygon is a body of its own. Here two hits of a car are the same wall when their directions are within the 0.8 above, for nose hits too. The latest hit counts, so a wall that bends stays one wall.
- The five voices are shared with the street props in the original, here each has five.
- A sound counts as sounding for 1 s.

Tests (`tests/test_world_hit_sounds.cpp`): `audio_world_hit_contacts`, `audio_world_hit_volume`, `audio_world_hit_voices`, `audio_world_hit_sides`, and with the player's files `audio_world_hit_bank` and `audio_world_hit_from_race`.

### Scraping along walls

NFS-6945. Code: `audio/scrape_sounds`, from the same contacts as the hits (`app/hit_sound_input`). Addresses are from Speed.exe 1.4 (US).

**Only walls scrape, and all of them sound the same.** The bank `SCRAPE_MB` holds one sample, and the game always asks for index 0. The kind of the contact (0x52f6f0) decides:

| Contact | Scraping |
|---|---|
| wall, ground | index 0, place 1 (0x531470) |
| car against car | none: the function that starts the sound (0x531080) returns at once |
| street prop | none: its test whether it may scrape (0x5314d0) always says no. A class for it exists (0x6f8188), but no caller gets there and the bank does not have it |

The surface plays no part. 0x52f650 only notes who takes part (player, prop, ground, two cars, any car).

What the program gets (starter 0x52f380, each frame 0x530e80 and 0x530d80):

| Parameter | Value |
|---|---|
| 0 volume | 20000 of 32767 (0x6f4f28) times the distance, the same reach as for hits (0x6f47a0) |
| 1 pitch | 0x1000 all the time (0x531121), the program does not use it |
| 2 direction | the one at the start. The game keeps a mean over the last frames as well, but never reads it |
| 3 sample | 0 |
| 4 strength | 0 to 127 for 0 to 40 m/s (0x6b6430 to 0x6b643c). It is the speed of the contact along the surface (contact +0x40), the one the sparks take, not an energy (0x531030) |

- The program makes volume and pitch of the strength: louder and higher with the speed, both waver a little.
- **Start and end**: it starts with the first push, there is no lowest speed. It ends 0.3 s after the last push (0x530a50, 0x7000d8) and fades within 0.133 s (0x5307e0).
- Opponents and traffic scrape too.

Assumptions and own values:

- In the original every wall polygon is a body with a sound of its own, so two can overlap for a moment where one ends. Here a wall that goes on is one sound, by the same rule as for the hits (`audio/world_contact`).
- The original has no limit for the number of these sounds, here there are five.
- Scraping with the roof or the floor on the ground is missing: the simulation reports walls only.
- Nobody has compared it with a recording of the original yet.

Tests (`tests/test_scrape_sounds.cpp`): `audio_scrape_contacts`, `audio_scrape_strength`, and with the player's files `audio_scrape_samples` and `audio_scrape_from_race`. Damaged files: `broken_engine_sounds`.

## Ambience

The background of the city: a stereo stream that belongs to the part of the city, and single noises at a place. `audio/ambience.*`, streams from `STRM_AMB_Stereo_MB.ast` and `STRM_AMB_MonoPoint_MB.ast`.

- **Part**: the boundary polygon the player is in (chunk 0x34152, the one that also picks the visible sections). Id 203 is part 3 of district B (0x5387c0).
- **Group**: the track picks a set of rows (0x520280, drag 0x52030c), district and number pick the group (0x538c50). In a tunnel (zone type 5, 0x5383aa) some parts have a group of their own (0x6f5570). Without a group the last one goes on.
- **Stream**: at random out of the group, none twice until all were heard (0x5396a0).
- **Change** (0x53ac30): the new one rises within 0.25 to 1.5 s, the old one stays 2 to 9 s longer; the faster the car, the shorter. Into and out of a tunnel 0.25 and 4 s.
- **Single noises** (0x53a160): entering a part that has some starts one of four, each with a place in the world. Not on drag tracks.

Which part has which group is data of Speed.exe: numbers only, in `audio/ambience_data.cpp` (checking it in was decided on NFS-6433). Its text form (`#` starts a comment):

```
sizes / volumes <per stereo group>        noise_size <n>    noise_volumes <per group>
track <id> <set>                          a track that is missing has set 1
row <set> <district> <group of part 1..9>, -1 none
tunnel <district> <group of part 1..9>
noise <district> <part> <4 groups>  <4 places x y z in m>
```

Assumptions: the reach of the single noises is the one of the opponents' engines; the fades follow a quarter of a circle; the old background keeps its level until its time is over.

Tests (`tests/test_road_sounds.cpp`, `audio_race_mix` in `tests/test_race_mix.cpp`): `audio_exhaust_pops`, `audio_traffic_rush`, `audio_traffic_horn`, `audio_ambience_table`, `audio_ambience_changes` (real banks, mixed offline), `audio_ambience_on_track` (parts along tracks 1001 and 1104). `audio_race_mix` names each of these sounds with its trigger and writes them all to `race_sounds.wav`. The turbo has `tests/test_turbo_sound.cpp`: `audio_turbo*`, `audio_engine_side`.

## Reverb (EAX 1.0)

`Speed.exe` 1.4 contains the EAX 1.0 property sets, but the game never switches them on, not even on a sound card with EAX. It has no reverb, so this engine has none either (issue #19). In a tunnel the echo you hear is the second exhaust voice, see [Springs, tunnels, passing objects, wind](#springs-tunnels-passing-objects-wind). The code belongs to EA's sound library, which the game uses with this part turned off.

What is in the library:

- 0x654210 sets EAX up: a hardware 3D buffer (11025 Hz, mono), its property set, and a check that the listener set (id at 0x6aab58) can be read and written. Only then is the flag 0x714075 set.
- 0x653a20 sets the listener: environment (property 1), volume (2), decay time (3), damping (4). Reverb type 0 means off, with volume 0.
- 0x656f90 sets the reverb mix of one buffer (property 1 of the set at 0x6aab48) to the level from the sound bank divided by 32767, only with the flag set.

Why it is never reached:

- 0x654340 calls the setup only if the library's flag 0x713ff3 is set. 0x651c60 sets it only if an output in its list has bit 0x10.
- 0x64e800 builds that list. With a hardware 3D voice count (0x713cc4) below 1 it holds only 0x24, without the bit. With 1 or more it holds 0x31, 0x32 and 0x24.
- Only 0x64e780 with parameter 3 writes the count. The game calls 0x64e780 twice (0x532b33, 0x532c5b), both times with parameter 0, so the count stays 0.
- The function that picks a reverb type (0x654f00) has one caller, 0x64f839 in the shutdown of the sound system (0x64f820), and it passes type 0. The game never picks a room, for a tunnel or anything else.
- The same missing bit keeps off the two buffers the software mixer would allocate for an effect (0x654b50, flag 0x713ff4; that they are for reverb is an assumption).

Found by reading the code and by searching the whole program for every call of and pointer to these addresses. Not measured on a running original: Windows since Vista has no hardware EAX.

## Special streams

`STRM_SpecialStream_MB.ast` has 33 streams. Speed.exe loads it for a race with nine groups of three (0x51eb3f, sizes 0x6f6b48, volumes 0x6f6fa8), and 0x538170 starts one stream of a group. 0x5381b0 decides when. `audio/special_streams.*`.

| Group | Streams | Plays when | Volume | In ours |
|---|---|---|---|---|
| 0 | 0 to 2, three recordings of 3 to 4 s | the engine of a player blows up (`Engine+0x94`) and the car is not totaled: 0x538281, second player 0x5382cb | full | yes |
| 1 | 3 to 5, three recordings of 2 to 3 s | a player's car is totaled (byte +0x874 of the racer, set at 0x465e28): 0x5382f6, second player 0x538336 | full | yes |
| 3 | 9 to 11, three times the same, 18 s | the train of 1201 is near: 0x538242, see [module-train.md](module-train.md#sound) | full | yes |
| 4 | 12 to 14, three times the same, 14 s | the plane of 1004 is in reach: 0x5381ca, see [module-plane.md](module-plane.md#sound) | 23169 of 32767 | yes |
| 2, 5 to 8 | 6 to 8, 15 to 26 | never, all six calls of 0x538170 are named above | 23169 of 32767 | no |

- **Once per race** each, for groups 0 and 1 once per player. The plane is the exception, it starts again when it comes back into reach.
- **When**: groups 0, 1 and 3 only while the race is on (state 4, 0x538235) and only on the six drag tracks 1201, 1202, 1206, 1207, 1210 and 1214 (switch at 0x5383e5). The opponents are not heard.
- **A crash** ruins the engine too (heat 1.5, 0x465d00). Then only group 1 plays. A car with a blown engine rolls on while the others race and can still be totaled, then both are heard.
- **Which stream**: at random, none twice until all of the group were heard (0x5396a0, the way 1 of 0x5392d1).
- **Place**: only groups 3 and 4 have one (0x53d49b). A blown engine and a crash are heard in the middle, at full volume.
- **Two voices** (0x538090). A third recording takes the voice of the group with the higher number, the first voice if both are the same: a crash cuts off the train. The code would first take a voice that has played for 5 s (0x6cc8b8), but no place was found that counts this time (+0x78 of the voice is only ever set to 0), so ours leaves that out.
- **Level**: stream 4 of the mixer, [Level of the whole mix](#level-of-the-whole-mix). Silent in the pause.

Nobody has compared the sounds with a recording of the original yet.

Tests (`tests/test_special_streams.cpp`): `special_streams_once_per_race`, `special_streams_two_voices`, `special_streams_two_players`, `special_streams_engine_in_a_race`, `special_streams_crash_in_a_race`. The train: `train_sound`, `train_sound_volume`. The plane: `plane_sound_in_a_race`, `plane_sound_once_in_reach`, `plane_sound_volume`.

## Speech

Speed.exe speaks only in its menus. All callers of `PlaySpeechStream` 0x51c830 are menu code, there is no race commentary. The 277 lines are grouped into 95 events; a line is stream "lines of the earlier events" + line (0x539b10), chosen at random and not repeated until all lines of the event were heard (0x5396a0).

The mapping from menu situation to event is data of Speed.exe: numbers only, in `audio/speech_data.cpp` (checking it in was decided on NFS-5784). Its text form (`#` starts a comment):

```
lines <count of event 0> <count of event 1> ...
<kind> <key> <value>
```

| kind | key | value | when | original |
|---|---|---|---|---|
| `screen` | package name, tuner `...fng:<part 0..8>` | event | first visit of a career screen, once per career | 0x4cd2a0, table 0x6fa7f0, 0x50a5d0 |
| `briefing` | event id | event | event briefing opens | 0x4c53c0, table 0x6fa5d0 |
| `rival` | event id | line of event 0x59, -1 random | after the briefing line, events with a reward of kind 1 | 0x4c5200, 0x4c5fa0 |
| `result` | event id | event | result screen closes after a win | 0x49bad9, table 0x6fa738 |
| `cover` | magazine name hash (8 hex digits) | line of event 0x59, -1 random | magazine cover opens | 0x513780 |

Flow: `FrontEndFlow::take_speech_cues` -> `MenuMode::speak` -> `GameAudio::say`; the line after a race comes from `leave_career_race`. Leaving a screen cuts its line, the one after a race plays on. Films hold the queue back, the start of a race empties it. The log names every line (`Speech: <cue> -> event, line, stream`) and what was mixed of it (`Speech: stream n mixed x s, peak p`). Lines spoken once are saved as `heard <key>` in the career. The bank is `STRM_English_Speech_MB.ast`, or the one of the installed language.

The reward screens (`0x4c6c00`, `0x4c76d0`) have their own cues, `junkman <event>` and `samantha <event>`. The table of the original also names events 68 and 85 for the Junkman; no event of the data leads there.

Tests (`tests/test_speech.cpp`): `speech_table`, `speech_picker`, `speech_original_table`, `speech_player` (real bank, mixed offline), `speech_screen_cues` (career menus raise the cues).

## Offene Punkte

- Angehört hat noch niemand etwas davon; die Annahmen oben sind nach Gehör zu prüfen (`.local/audio/race_sounds.wav` aus `audio_race_mix`, `NFSU_AUDIO_EXPORT=1` für Musik und Motor).
- Nicht gebaut: eigene Tonzeilen von Garage und Karriere (0x746be8, `FE_MB`).
- Wie das Spiel die float-Proben beim Mischen nach 16 Bit wandelt, ist nicht geprüft (hier: Rundung zur Null, Begrenzung).
- Codec 9 (PCM 8 Bit) und mehrkanaliges EA-XA in Bänken kommen in den Daten nicht vor und sind nicht umgesetzt.
- Erstes Öffnen eines tiefen Stroms läuft die Chunks bis dorthin ab (Menülied 19: rund 100 MB). Auf dem Entwicklungsrechner nicht spürbar, auf dem XP-Testrechner mit Festplatte vermutlich eine bis zwei Sekunden. Schneller Weg: das STRMBANK-Verzeichnis lesen (Lage je Datei verschieden, +0x1d0 oder +0x1e0) und gegen SCHl prüfen.
- Auf dem XP-Testrechner (XP, echte Hardware) noch nicht gelaufen.
- `Mixer::render` dekodiert unter der Sperre und liest aus der eingeblendeten Datei. Ein Seitenfehler auf einer Festplatte aus der XP-Zeit, während die Stadt vom selben Laufwerk streamt, könnte länger als die 100 ms Vorlauf dauern. Ausweg, falls es knackt: Ströme in einem eigenen Faden vorausdekodieren oder den Vorlauf erhöhen.
- `gfx/com_ptr.h` wird hier nicht benutzt (eigene Freigabe in `AudioDevice`), weil `audio` nicht von `gfx` abhängen soll. Gehört der ComPtr nach `core/`, kann `device.cpp` ihn übernehmen.
