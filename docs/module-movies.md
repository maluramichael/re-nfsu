# Modul media: Filme

Stand 06.12.2026 (Karte 3444). Die Engine spielt `Movies/*.mad` mit eigenem Demuxer und Decoder. Gebaut nach den Beschreibungen im MultimediaWiki ("Electronic Arts MAD", "EA ADPCM", "Electronic Arts Formats"); ffmpeg 7.1.1 (`eamad.c`, `eaidct.c`, `electronicarts.c`, `adpcm.c`, LGPL) wurde nur gelesen und dient als Vergleich, Code ist keiner übernommen.

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/media/ea_movie.{h,cpp}` | Behälter: Chunks, Bildliste, Tonkopf und Tonblöcke, Länge |
| `engine/media/mad_decoder.{h,cpp}` | Bilddecoder (Intra, Bewegung, IDCT), Ausgabe YUV 4:2:0 |
| `engine/media/bit_reader.h`, `mpeg1_ac.{h,cpp}` | Bitstrom und die Huffman-Codes aus ISO 11172-2 |
| `engine/media/yuv.{h,cpp}` | YUV (Videobereich, BT.601) nach BGRA |
| `engine/media/movie_player.{h,cpp}` | Takt: welches Bild bei welcher Zeit, Abgleich mit dem Ton |
| `engine/media/movie_names.{h,cpp}` | Grundname zu Dateiname je Sprache |
| `app/disclaimer_mode.{h,cpp}`, `engine/frontend/disclaimer_screen.{h,cpp}` | Order of the intro (`intro_request`) and the notice between the films |
| `engine/audio/scdl.{h,cpp}` | Tonblock `SCDl`, gemeinsam mit den Musikströmen (`stream_bank`) |
| `engine/gfx/video_surface.{h,cpp}` | Textur je Bild und ein Rechteck |
| `app/movie_mode.{h,cpp}` | Modus `movie`, `with_movies` (erst Filme, dann der Folgemodus) |

`engine/media` hat keine Windows- und keine D3D-Abhängigkeit.

## Format

Eine Datei ist eine Folge von Chunks `{Kennung, u32 Größe samt Kopf, Daten}`: Bilder `MADk` (Intra), `MADm` (mit Bezug) und `MADe` (mit Bezug, selbst nie Bezug), dazwischen der Ton `SCHl` (Kopf `PT`), `SCCl`, `SCDl` (Blöcke), `SCEl` (Ende). Der Aufbau eines Bildes steht in `mad_decoder.h`, der eines Tonblocks in `scdl.h`.

Die Filme des Spiels (deutsche Installation, 22 Dateien, 12124 Bilder): 512 x 256 oder 512 x 512, Ton EA-XA Stereo mit 44100 Hz (`logo_ger.mad`: 48000 Hz).

Zwei Befunde, die nicht in der Beschreibung stehen:

- **Bildrate 30000/1001.** Der Bildkopf nennt 33 ms. Die Tonspur ist aber bei 17 der 22 Filme auf die Millisekunde so lang wie Bildzahl * 1001/30000 s (`e3_title.mad`: 2426 Bilder, 80,948 s Ton). Mit 33 ms liefe der Titelfilm dem Ton um 0,9 s davon. 33 gilt deshalb als 29,97 Bilder je Sekunde.
- **Bilder hinter `SCEl`.** `GR07_GOD.mad` hat zwei Bilder hinter dem Tonende. ffmpeg verwirft sie, die Engine zeigt sie (365 statt 363).

Bei `THX_logo.mad` ist der Ton 1 s länger als das Bild (6,0 s zu 5,0 s), das letzte Bild bleibt so lange stehen.

## Prüfung gegen ffmpeg

`tests/data/movie_video_ref.txt` und `movie_audio_ref.txt` enthalten nur Prüfsummen (ffmpeg 7.1.1), die Kommandos stehen im Kopf der Dateien. `tests/test_movie.cpp`:

| Fall | Prüft | Ergebnis |
|---|---|---|
| `movie_video_matches_reference` | Adler-32 über Y, U, V je Bild | alle 12122 Bilder von ffmpeg bitgleich |
| `movie_audio_matches_reference` | Blöcke des Demuxers, ganzzahlig dekodiert wie bei ffmpeg: CRC32 gesamt und je Sekunde | alle 22 Filme bitgleich |
| | Ausgabe der Engine gegen diese Ganzzahlfassung | Mittel 23,9 Stufen, 57 von 35,8 Mio. Proben mehr als 64 daneben, größte Abweichung 4337 |
| `movie_decoder_synthetic`, `movie_yuv_video_range`, `movie_file_names`, `movie_skip_keys` | ohne Spieldaten | |
| `movie_player_timing` | Takt und Abgleich mit dem Ton an `THX_logo.mad` | |

**Abweichung beim Ton, Absicht.** Die Engine dekodiert die Filme mit `audio::EaXaDecoder`, also wie das Spiel (0x65fad0: Gleitkomma, Verlauf unbegrenzt). ffmpeg rechnet ganzzahlig:

1. Es schneidet jede Probe ab (`>> 8` ohne Rundung). Im rückgekoppelten Filter läuft der Fehler auf und verschiebt die Ausgabe um bis zu rund 50 Stufen nach unten. Dieselbe Ganzzahlrechnung mit Rundung liegt im Mittel nur etwa 2,5 Stufen von der Spielfassung entfernt (gemessen mit einem Wegwerfskript).
2. Es begrenzt den Verlauf auf 16 Bit. Nach einer Übersteuerung (eine Stelle in `GR17_MET.mad`) laufen beide für einige Dutzend Proben weit auseinander; daher die 4337.

Außerdem dekodiert ffmpeg nur ganze Rahmen zu 28 Proben und lässt am Ende jedes Films weniger als 28 Proben weg.

## Wiedergabe

Der Modus `movie` bekommt eine Liste von Dateien und den Folgemodus. Je Film: Datei laden, Tonspur in einem Stück dekodieren und an den Mischer geben, Bilder nach der verstrichenen Zeit dekodieren. Weicht die Uhr um mehr als 0,25 s vom hörbaren Ton ab (Ruckler, gezogenes Fenster), folgt das Bild dem Ton.

- **Bildlage:** das 4:3-Rechteck der Oberfläche ohne Ganzzahlregel, außen schwarz. Die Filmobjekte der Pakete (`LS_EAlogo.fng`, `MU_UG_NewCareerFMV.fng`) sind 640 x 480, auch 512 x 256 wird darauf gezogen; die schwarzen Balken sind Teil des Bildes. `LS_THXMovie.fng` nennt 640 x 512; oben und unten werden 16 Pixel beschnitten (`MovieMode::draw_thx`).
- **Überspringen:** Esc, Eingabe, linke oder rechte Maustaste, immer nur der laufende Film. Ausgelöst wird beim Loslassen (`Window::take_release`), damit die Taste nicht im Menü ankommt; was beim Filmbeginn schon gedrückt war, zählt nicht. Alt+Enter überspringt nicht.
- **Fehlt eine Datei oder ist sie kaputt,** steht das in `nfsu.log` und es geht mit dem nächsten Film oder dem Folgemodus weiter.

### Sound in the real game flow

The decoder tests do not notice when the game never starts the sound of a movie. After each movie the mode therefore logs what reached the mixer: `Film: sound 3.2 s given, 3.2 s mixed, peak 0.679` (peak after all volumes, 1 is full scale, 0 is silence), or `Film: no sound started`. Hidden runs switch the sound off, `-showcase-sound` keeps the mixer running. On macOS nothing is audible then, on Windows DirectSound plays it.

| Run (macOS, 2026-12-22) | Movies with sound in the mixer |
|---|---|
| `-background -intro -showcase-sound` | EA logo and THX logo in full, title movie until the run ended |
| `-autopilot -showcase-sound` | the three intro movies, `GR01_DAY` before the prologue race and `GR02FANS` after the win, each until the autopilot skips it |

Test `movie_sound_in_real_game_flow` (macOS, needs the game data) starts the program itself with the intro and reads that line. All movies go through the same `MovieMode`, there is no second path. Not covered: a listening test, and a run on Windows.

## Welche Filme wann

**Dateinamen** sind lokalisiert (`MoviePlayer::BuildPath` 0x4f57a0, `GetLocalizedLogoMovie` 0x59fd70). Die Tabelle des Spiels ist nicht übernommen, `movie_names.cpp` bildet ihr Muster nach: `logo_eng` wird `logo_ger`, `logo_fre` usw.; Story- und Erklärfilme bekommen in vier Sprachen ein Kürzel (`GR`, `FR`, `IT`, `SP`), bei zwei Unterstrichen fallen diese weg (`02_FAN_S` wird `GR02FANS`). Genommen wird die erste Datei, die es gibt.

**Vorspann** (nur wenn `skip_intro` aus ist, `-intro`, und ohne `-mode` oder mit `-mode menu`):

1. EA-Logo `logo_<Sprache>` (`LS_EAlogo.fng`, 0x4deaa0)
2. `thx_logo` (`LS_THXMovie.fng`)
3. Titelfilm `e3_title` (`LS_IntroFMV.fng`)

Beleg: Der Bildschirmablauf (Konstruktor 0x4de1e0) nimmt aus der Zeigertabelle ab 0x6fa1a4 je nach `[0x6f21ac]` eine von zwei Folgen. Im Abbild steht dort 1, also DiscError, EAlogo, THXMovie, Disclaimer_PC, IntroFMV, Splash_PC. Die andere Folge (values 0 and 5; the US executable has 0 there, the European one 1, so 0 is North America) spielt `na_boot` und `psa`; diese Dateien gibt es in der deutschen Installation nicht.

**Disclaimer** (NFS-6431): between THX and the title film the game shows `LS_Disclaimer_PC.fng`, a page and no film (screen 0x4de600). Its handler 0x4de880 goes on after more than 7.0 seconds (0x6b6ad4) and reads no key, so it cannot be skipped here either. Texts and font come from the language file and `GLOBALA.BUN`, the background is `PC_LOAD`. Test: `disclaimer_screen`.

**Title page** (NFS-7655): `LS_Splash_PC.fng` follows the title film and starts it again after 30 s without a key, see [frontend/spielerprofile.md](frontend/spielerprofile.md#title-page-nfs-7655).

**Story-Filme** der Karriere aus den Eventdaten (`CareerEvent::movie_before/lost/won`): vor dem Rennstart `movie_before`, beim Verlassen des Rennens (Ergebnis, Aufgeben) `movie_won` oder `movie_lost`. Die Events 7, 15, 16, 78, 92, 111, 112 und 113 haben solche Filme.

Event 0 plays `01_DAY` before the prologue race and `02_FAN_S` after the win. The first garage visit in a career plays `04_GUM_S`. See [the reward and movie flow](frontend/reward-screens.md#movies).

### Order around the briefing

The career map and the briefing each start movies (Speed.exe 1.4):

- Events 7, 15 and 92: accepting the event on the map plays `movie_before`, then the briefing opens (map screen 0x4c4fdb, the three ids in 0x4c4ee0). The start from the briefing shows no movie.
- All others: the movie runs between the briefing and the race (0x4c5e43).

Engine: `movie_before_briefing` and `movie_before_race` in `engine/game/career.h`. Test `movie_order_around_briefing`.

### Drag and drift explainers

The quick race mode list shows "[T] Play Drag Tutorial" (or Drift) on the focused mode; the hint is part of `MU_QuickRaceModeSelect.fng`. The screen opens `MU_UG_MovieTheaterViewer.fng` for mode 5 or 6 (0x4b7d32), which plays `eng_drag` (in the language of the copy) or `drift` (0x4c3a40). After the movie the list is back on that mode. A mouse click on the hint opens it too (0x4b7dd0). Tests `movie_explainers`, `menu_mouse_explainer`.

### Subtitles

Chunk `0x39010` in `FrontEnd/FrontB.lzc` holds 20 entries, one per movie name (`05_ENG`, `02_FAN_s`, `DRIFT`, `ENG_DRAG`): per line a second and a language hash (loader 0x5ab640, `engine/assets/movie_subtitles.h`). A line shows once the movie is past its second (0x5ab5a0) in the object `SubTitleString` of the movie package. The original does this only for the languages 5 to 8: Dutch, Swedish, Korean and Chinese (0x4e8420), so does the engine (`shows_movie_subtitles`). The log has one line `Film: subtitle at ...` per text. Tests `movie_subtitle_format`, `movie_subtitle_line`. Seen on screen: Dutch and Korean; Chinese needs the texts of a Chinese copy.

## Aufwand

Auf dem Entwicklungsrechner (Release, Win32): Dekodieren eines Bildes im Mittel 0,7 bis 0,9 ms (Test über alle Filme), mit Farbwandlung und Textur im Spiel 0,3 bis 2,1 ms je nach Film. Auf dem XP-Testrechner nicht gemessen, dort auch nicht gelaufen. Den Ton hat noch niemand angehört (Läufe nur im Hintergrund, stumm).
