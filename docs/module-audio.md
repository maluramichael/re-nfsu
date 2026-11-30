# Modul audio: Ton über DirectSound 8

Karte #3253, Paket "audio". Code unter `engine/audio/`, Tests in `tests/test_audio.cpp`.

## Was das Modul kann

- Musik, Umgebung, Sonderströme und Sprache aus den Strombänken `SNDSTREAMS/*.ast` und `SpeechStreams/*.ast` lesen und als EA-XA dekodieren, blockweise beim Abspielen (die Musikdatei hat 133 MB und wird nur eingeblendet, nicht geladen).
- Proben aus den Soundbänken `Sound/**/*.abk` lesen (PCM 16 Bit und EA-XA) mit Schleifenpunkten. Das x86-Codemodul in jeder `.abk` wird nicht ausgeführt, gelesen wird nur die BNKl-Bank.
- Eigener Software-Mischer: beliebig viele Stimmen, jede mit eigener Abtastrate, Tonhöhe, Lautstärke und Balance, lineare Interpolation, Ausgabe 16 Bit Stereo.
- Ausgabe über DirectSound 8: ein Ringpuffer von 500 ms, ein Mischfaden füllt ihn alle 10 ms rund 100 ms vor dem Abspielzeiger. Fällt das Gerät aus, läuft das Spiel stumm weiter (`try_open_audio`).
- WAV-Schreiber zum Anhören dekodierter Ströme.

Auf Build-Rechner gemessen (Test `audio_device_live` mit Menülied 19 = Strom 20 und Motorschleife C0U0): DirectSound-Puffer in 3 s mit 3,32 s Ton gefüllt, keine Unterläufe, kein DirectSound-Fehler. Angehört hat es noch niemand, das steht aus. Spektrogramm des dekodierten Menülieds: `~/.claude/screenshots/re-nfsu/3253/audio-menulied19-strom20-spektrogramm.png` (Takt als senkrechte Linien, Obertöne als waagrechte; Rauschen sähe gleichmäßig grau aus).

## API

| Datei | Inhalt |
|---|---|
| `audio/pt_header.h` | `SoundHeader parse_pt_header(ByteView, size_t pt_offset)`, `enum class Codec` |
| `audio/ea_xa.h` | `EaXaDecoder::decode(src, offset, samples, out, stride)`, Verlauf bleibt über Aufrufe erhalten, `clipped()` |
| `audio/mapped_file.h` | `MappedFile` (RAII, nur lesend eingeblendet) |
| `audio/stream_bank.h` | `StreamBank(path)`: `stream(i)` indiziert nur bis i, `count()` die ganze Datei; `StreamDecoder(data, info)`: `read(out, frames)`, `rewind()` |
| `audio/sound_bank.h` | `SoundBank::load(path)`, `samples()`, `find_slot()`, `decode(sample)` ergibt `PcmSound` |
| `audio/mixer.h` | `PcmSource`, `SampleSource(sound, loop)`, `StreamSource(bank, index, loop)`, `Voice` (`set_volume`, `set_pan`, `set_pitch`, `stop`, `finished`), `Mixer` (`play`, `stop_all`, `render`, `set_master_volume`) |
| `audio/device.h` | `AudioDevice(HWND, rate = 44100)`, `mixer()`, `try_open_audio(HWND)` |
| `audio/game_sounds.h` | Pfade (`music_bank_path`, `speech_bank_path`, `engine_bank_path`, ...), `song_stream_index`, `kFirstMenuSong`, `engine_family_for_car` |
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
| c1 = {0, 0.9375, 1.796875, 1.53125} (0x6eac18), c2 = {0, 0, -0.8125, -0.859375} (0x6eac28) | Speicherabbild `dump/1/image.bin` |
| Schritttabelle 0x6eac38: 16 x 16 float, Zeile s = Nibble mit Vorzeichen * 2^(12 - s) für s = 0..12, Zeilen 13..15 null | Speicherabbild, jeder der 256 Werte gegen die Formel geprüft |
| Kopfbyte 0xEE: Rohrahmen, Verlauf aus Byte 1..2 (letzte) und 3..4 (vorletzte), dann 28 Proben, alles 16 Bit big-endian, 61 Byte | 0x65f930 |
| Nach einem Rohrahmen überschreibt das Spiel die Ausgabeproben 26 und 27 mit dem gespeicherten Verlauf (vorletzte, letzte) | 0x65fad0 direkt nach dem Aufruf von 0x65f930 |
| SCDl-Block: +8 Probenzahl (Bit 31 ausgeblendet), +0xc je Kanal u32-Offset, Kanaldaten ab +0xc + 4 * Kanäle + Offset | 0x6505f0 |
| AST: SCHl, SCCl, SCDl..., SCEl, dazwischen nur Nullfüllung; Stromzahlen Musik 27, Stereo-Umgebung 320, Mono 102, Sonderströme 33, Sprache 277; Musik 97 min | Caliko06 `docs/re/sound.md` Abschnitt 1, `tools/re/ast.py` |
| ABKC: +0x10 Modulnummer, +0x14 Dateigröße, +0x20/+0x24 Bank; BNKl: u16 Version, u16 Plätze, u32 Größe, ab +0x10 selbstrelative Offsets auf PT-Köpfe; 106 Dateien, 94 mit Bank, 469 Proben, 6,7 min | Caliko06 `tools/re/abkbank.py`, sound.md Abschnitt 1 |
| Lied k ist Musikstrom k + 1, Strom 0 (30 s) außerhalb; Lieder 0..18 Rennen, 19..25 Menü | sound.md Abschnitt 3, Liedwahl 0x53c3a0, Tabelle 0x6f4d08 |
| Motorbänke `Sound/CAR_<A>/ENG_UG_<B>/C<A>U<B>_M0_ENG_MB.abk`, drei Schleifen; Familie je Fahrzeugindex (Tabelle 0x6f8100, bei Caliko06 als I markiert) | sound.md Abschnitte 1 und 4, Namensauflöser 0x521c80 |
| STRMBANK-Verzeichnis: u32 Anzahl, je Strom {1, Offset in der .ast, 0}; Sprache bei +0x1d0 | sound.md Abschnitt 6 |

## Gemessene Befunde (eigene Messung an den Spieldaten)

- Alle 759 Ströme tragen keinen Tag 0xA0 (also Codec 10, EA-XA) und Version 2. Raten: Musik und Sprache 22050 Hz, Umgebung und Sonderströme 24000 Hz.
- Je Strom ist die Summe der SCDl-Probenzahlen gleich Tag 0x85, und der Wert im SCCl gleich der Zahl der SCDl.
- Bänke: 365 Proben mit Codec 8, 104 ohne Tag (EA-XA); alle einkanalig; 149 mit Schleife (Tags 0x86/0x87, 0x87 ist die letzte Probe einschließlich). Codec 8 ist little-endian: Glätte (mittlerer Probenabstand / RMS) 0,22 bei LE gegen ein Vielfaches bei BE.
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
| `audio_sound_banks` | 106 Dateien, 94 Bänke, 469 Proben, 6,7 min, Codecs, jede Probe dekodierbar, Schleifen |
| `audio_engine_loop` | C0U0-ENG-Schleifen, Mischer offline: Schleife und Strom laufen 4 s, Stopp entfernt die Stimme |
| `audio_device_live` | nur mit `NFSU_AUDIO_LIVE=1`: 3 s über DirectSound, Puffer wird gefüllt |

`NFSU_AUDIO_EXPORT=1` schreibt Hörproben nach `.local/audio/` (Musikstrom 0 und 20, Motorschleife, Mischung).

XP-Tauglichkeit: `dumpbin /imports nfsu_test.exe` zeigt DSOUND.dll nur mit Ordinal 11 (`DirectSoundCreate8`, ab DirectX 8), sonst nur KERNEL32/USER32-Funktionen, die XP SP3 hat. Kein dxguid.lib nötig (kein `QueryInterface`).

## Offene Punkte

- Motorklang ist nur eine Schleife mit Tonhöhe. Das Spiel mischt vier Stimmketten über Kurven aus dem Patch-Modul (sound.md Abschnitt 5, Kurven dort dumpbar, Bedeutung I). Eine Überblendung der drei Schleifen nach Drehzahl wäre eine eigene Annahme.
- Liedtitel (Tabelle 0x6f4d08) stehen nur in der Exe; ohne sie gibt es keine Anzeige "Titel/Interpret".
- Die Reihenfolge der Lieder (Feld 0x758b58) und die EA-Trax-Schalter kommen aus dem Spielstand; hier wählt der Aufrufer das Lied.
- Lautstärken: die neun Regler (Caliko06 `docs/re_audio_default.md`, Grundwert 0.9) sind noch nicht angebunden; `Mixer::set_master_volume` und `Voice::set_volume` sind die Stellen dafür.
- Wie das Spiel die float-Proben beim Mischen nach 16 Bit wandelt, ist nicht geprüft (hier: Rundung zur Null, Begrenzung).
- Codec 9 (PCM 8 Bit) und mehrkanaliges EA-XA in Bänken kommen in den Daten nicht vor und sind nicht umgesetzt.
- Erstes Öffnen eines tiefen Stroms läuft die Chunks bis dorthin ab (Menülied 19: rund 100 MB). Auf Build-Rechner nicht spürbar, auf XP-Testrechner mit Festplatte vermutlich eine bis zwei Sekunden. Schneller Weg: das STRMBANK-Verzeichnis lesen (Lage je Datei verschieden, +0x1d0 oder +0x1e0) und gegen SCHl prüfen.
- Auf XP-Testrechner (XP, echte Hardware) noch nicht gelaufen, und auf Build-Rechner noch nicht angehört.
- `Mixer::render` dekodiert unter der Sperre und liest aus der eingeblendeten Datei. Ein Seitenfehler auf XP-Testrechners Festplatte, während die Stadt vom selben Laufwerk streamt, könnte länger als die 100 ms Vorlauf dauern. Ausweg, falls es knackt: Ströme in einem eigenen Faden vorausdekodieren oder den Vorlauf erhöhen.
- `engine/CMakeLists.txt`: die Zeile `target_link_libraries(nfsu_engine PUBLIC d3d9 dsound)` ändern vermutlich auch andere Pakete (etwa `dinput8`), beim Zusammenführen auf Konflikt achten.
- `gfx/com_ptr.h` wird hier nicht benutzt (eigene Freigabe in `AudioDevice`), weil `audio` nicht von `gfx` abhängen soll. Gehört der ComPtr nach `core/`, kann `device.cpp` ihn übernehmen.

## Integrationsnotiz für app/main.cpp

Das Tongerät nach dem Fenster anlegen, damit es vor dem Fenster zerstört wird. Ohne Gerät gibt `try_open_audio` nullptr zurück und das Spiel läuft stumm weiter. Fehlende Tondateien sollen das Spiel nicht beenden, deshalb steht der Aufbau in try/catch.

```cpp
#include "audio/device.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/sound_bank.h"
#include "audio/stream_bank.h"

// in run(), direkt nach "Window window(...)":
std::unique_ptr<audio::AudioDevice> sound = audio::try_open_audio(window.handle());
std::shared_ptr<audio::Voice> music, engine;
if (sound) {
    try {
        auto music_bank = std::make_shared<audio::StreamBank>(audio::music_bank_path(opt.data_dir));
        // Menü: erstes Menülied (Lied 19 = Strom 20), im Kreis.
        music = sound->mixer().play(
            std::make_unique<audio::StreamSource>(music_bank, audio::song_stream_index(audio::kFirstMenuSong), true), 0.6f);
        if (opt.mode == "track") {
            const audio::SoundBank eng = audio::SoundBank::load(audio::engine_bank_path(opt.data_dir, 0, 0));
            auto loop = std::make_shared<audio::PcmSound>(eng.decode(eng.samples()[0]));
            engine = sound->mixer().play(std::make_unique<audio::SampleSource>(loop, true), 0.4f);
        }
    } catch (const std::exception& e) {
        log_line("Ton: %s", e.what());
    }
}

// je Bild, sobald es eine Drehzahl gibt (0..1 von Leerlauf bis Begrenzer):
//   if (engine) engine->set_pitch(0.6f + rpm_fraction * 1.4f);
// Rennen statt Menü: music->stop(); dann ein Lied 0..18 mit song_stream_index(k) starten.
```

Für einen Ton beim `-shot`-Lauf ist nichts nötig: der Puffer spielt mit `DSBCAPS_GLOBALFOCUS` auch ohne Fokus, das Beenden räumt über die Destruktoren auf.
