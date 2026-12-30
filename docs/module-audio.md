# Modul audio: Ton über DirectSound 8

Paket "audio". Code unter `engine/audio/`, Tests in `tests/test_audio.cpp`, `tests/test_race_audio.cpp` und `tests/test_engine_sound.cpp`.

## Parts

| File | Sections |
|---|---|
| [module-audio/music.md](module-audio/music.md) | Lautstärken, EA Trax |
| [module-audio/driving.md](module-audio/driving.md) | Fahr- und Menügeräusche, Tyres, Engine sound, Revs before the start, Road, turbo, exhaust, traffic |
| [module-audio/impacts-and-wind.md](module-audio/impacts-and-wind.md) | Street props, Springs, tunnels, passing objects, wind |

## Was das Modul kann

- Musik, Umgebung, Sonderströme und Sprache aus den Strombänken `SNDSTREAMS/*.ast` und `SpeechStreams/*.ast` lesen und als EA-XA dekodieren, blockweise beim Abspielen (die Musikdatei hat 133 MB und wird nur eingeblendet, nicht geladen).
- Proben aus den Soundbänken `Sound/**/*.abk` lesen (PCM 16 Bit und EA-XA) mit Schleifenpunkten. Das x86-Codemodul in jeder `.abk` wird nicht ausgeführt. The mixing rules of the engines, the wind, the hits and the tyres are read from it, see [The mixing rules in the bank](module-audio/driving.md#the-mixing-rules-in-the-bank).
- Eigener Software-Mischer: beliebig viele Stimmen, jede mit eigener Abtastrate, Tonhöhe, Lautstärke und Balance, lineare Interpolation, Ausgabe 16 Bit Stereo.
- Ausgabe über DirectSound 8: ein Ringpuffer von 500 ms, ein Mischfaden füllt ihn alle 10 ms rund 100 ms vor dem Abspielzeiger. Fällt das Gerät aus, läuft das Spiel stumm weiter (`try_open_audio`).
- WAV-Schreiber zum Anhören dekodierter Ströme.
- Fahrgeräusche (Reifen, Fahrtwind, Stöße, Schleifen an der Wand, Nitro, Schalten), Countdown und Menütöne.
- Engines of the player and the opponents, eight voices per car as in the original.
- EA Trax: Liedliste mit Schalter je Lied, wie im Original der Reihe nach.
- Own MP3s from a folder instead of the songs of the game, see [Music folder](module-audio/music.md#music-folder).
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
| `audio_song_titles`, `frontend_song_chyron` | Title, artist and album of each song; the popup on Chyron.fng and how long it stays |
| `audio_tyres_*`, `audio_race_events`, `audio_race_collisions` | Befehle der Fahrgeräusche aus künstlichen Eingaben |
| `audio_menu_sounds`, `audio_menu_events` | Plätze der Menütöne; welche Taste im Menü welchen Ton verlangt |
| `audio_menu_sounds_by_screen`, `audio_menu_banks`, `audio_garage_events` | Which screen changes the sounds; every menu sound has a sample, at the place the bank's program takes; keys in the garage |
| `audio_race_banks` | alle Bänke je Auto, Stufe und Rennart haben die benutzten Plätze |
| `audio_race_mix` | 12 s nach Drehbuch offline gemischt: Dauer, Pegel je Abschnitt, Stille danach; schreibt `.local/audio/race_sounds.wav` |
| `audio_race_drive` | Rennen ohne Fenster auf 1001 mit der Brücke der App: Countdown, Schalten, Fahrtwind, Reifen nicht dauerhaft |

`NFSU_AUDIO_EXPORT=1` schreibt Hörproben nach `.local/audio/` (Musikstrom 0 und 20, Motorschleife, Mischung).

XP-Tauglichkeit: `dumpbin /imports nfsu_test.exe` zeigt DSOUND.dll nur mit Ordinal 11 (`DirectSoundCreate8`, ab DirectX 8), sonst nur KERNEL32/USER32-Funktionen, die XP SP3 hat. Kein dxguid.lib nötig (kein `QueryInterface`).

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

`Speed.exe` 1.4 contains the EAX 1.0 property sets, but the game never switches them on, not even on a sound card with EAX. It has no reverb, so this engine has none either (issue #19). In a tunnel the echo you hear is the second exhaust voice, see [Springs, tunnels, passing objects, wind](module-audio/impacts-and-wind.md#springs-tunnels-passing-objects-wind). The code belongs to EA's sound library, which the game uses with this part turned off.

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
- **Level**: stream 4 of the mixer, [Level of the whole mix](module-audio/music.md#level-of-the-whole-mix). Silent in the pause.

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

## Menu sounds

The menu flow notes a `MenuSound` per key (`core/menu_sound.h`), `menu_sample` in `audio/race_sounds.h` knows its sample. Speed.exe 1.4: a key becomes an event (names at 0x6f8a48), and `0x4cd180` turns event and screen into an id. `PlayUISoundFX` 0x51c770 plays ids below 0x12 from `FE_COMMON` (place = id + 1), those from 0x12 to 0x52 from `FE_MB` with the id minus 0x12. The program of that bank (class `PlayFrontEndSample`, 0x522870) has a sample for the ids 0x27 to 0x4b (place = id - 0x26) and 0x50 to 0x52. Read with our own reader of bank programs, test `audio_menu_banks`. One voice sounds, the two quiet side voices of the program never start.

0x4cd0d0 sorts the screens by the hash of their package:

| Screens | List | Left, Right | Up, Down | Select | Code |
|---|---|---|---|---|---|
| all others: main menu, map, briefing, ranking, magazines, options, windows | | 2, 3 | 0, 1 | 4 | 0x4ccd20 |
| garage (`MU_Garage*`), car list, CUSTOMIZE RIDE | 0x746c90 | 0x30, 0x31 | silent | 4 | 0x4cce70 |
| first career car | 0x746da4 | 0x2c, 0x2d | silent | 0x28 | 0x4cce10 |
| EA Trax | 0x746c04 | 0x4c: no sample, silent | 0, 1 | 0x29 | 0x4ccc90 |

Back is 5 and a window 10 everywhere. `MU_GaragePresets` is in none of the lists. So the career has sounds of its own only for the first car and in the garage.

These sounds are played by the pages themselves:

| What | Id | Code |
|---|---|---|
| Visual parts, instead of Select: body, rims, accessories, paint, decals, vinyls | 0x33, 0x34, 0x35, 0x36, 0x3d, 0x3e | 0x505f32 |
| Performance parts, instead of Select: weight, chassis, engine, turbo, nitrous, ECU, transmission, tyres, brakes | 0x41, 0x49, 0x42, 0x43, 0x44, 0x48, 0x45, 0x46, 0x47 | 0x50a2bc |
| Other group of paints | 0x3b | 0x4db87a |
| Colours of a vinyl; without a vinyl or without colours 7 | 0x28 | 0x4e365c, 0x4e35ea, 0x4e3634 |
| "Customize" in the car list | 0x28 | 0x4bce89 |

Different here:

- Our page of the performance parts joins two pages of the original. Assumption: its rows sound like Left and Right there, and Accept like opening the part.
- Not used, because our menus do not have the place: 0x2f, the answer to the question for the transmission before a quick race (0x4bcb97, 0x4bcdb0); 0x29 to 0x2b, the keyboard on the screen (0x4ec6a2 to 0x4ec7b3).
- Dead in the PC version: the rows for `ColorPicker.fng` (0x4ccda0) and `LS_Splash.fng`. The game opens `PC_ColorPicker.fng` and `LS_Splash_PC.fng`, and these sound like all others.
- The volume 0.8 is an assumption, for both banks.

## Offene Punkte

- Angehört hat noch niemand etwas davon; die Annahmen in diesem Modul sind nach Gehör zu prüfen (`.local/audio/race_sounds.wav` aus `audio_race_mix`, `NFSU_AUDIO_EXPORT=1` für Musik und Motor).
- Wie das Spiel die float-Proben beim Mischen nach 16 Bit wandelt, ist nicht geprüft (hier: Rundung zur Null, Begrenzung).
- Codec 9 (PCM 8 Bit) und mehrkanaliges EA-XA in Bänken kommen in den Daten nicht vor und sind nicht umgesetzt.
- Erstes Öffnen eines tiefen Stroms läuft die Chunks bis dorthin ab (Menülied 19: rund 100 MB). Auf dem Entwicklungsrechner nicht spürbar, auf dem XP-Testrechner mit Festplatte vermutlich eine bis zwei Sekunden. Schneller Weg: das STRMBANK-Verzeichnis lesen (Lage je Datei verschieden, +0x1d0 oder +0x1e0) und gegen SCHl prüfen.
- Auf dem XP-Testrechner (XP, echte Hardware) noch nicht gelaufen.
- `Mixer::render` dekodiert unter der Sperre und liest aus der eingeblendeten Datei. Ein Seitenfehler auf einer Festplatte aus der XP-Zeit, während die Stadt vom selben Laufwerk streamt, könnte länger als die 100 ms Vorlauf dauern. Ausweg, falls es knackt: Ströme in einem eigenen Faden vorausdekodieren oder den Vorlauf erhöhen.
- `gfx/com_ptr.h` wird hier nicht benutzt (eigene Freigabe in `AudioDevice`), weil `audio` nicht von `gfx` abhängen soll. Gehört der ComPtr nach `core/`, kann `device.cpp` ihn übernehmen.
