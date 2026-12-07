#pragma once
// EA Trax: welches Lied im Menü und im Rennen läuft. Nur Logik, ohne Gerät und ohne Dateien.
//
// Aus Speed.exe (Adressen der eigenen Exe, docs/module-audio.md "EA Trax"):
//   Liste mit 26 Einträgen {Lied, Schalter} bei 0x758b48 (8 Byte je Eintrag). Schalter 0 Off, 1 Menu, 2 Race,
//   3 All (Beschriftungen des EA-Trax-Bildschirms 0x4d5c40). Vorgabe 0x4aa88d: Reihenfolge wie die Liedtabelle,
//   Lieder mit "FE" auf Menu, mit "IG" auf Race.
//   Liedwahl 0x53c3a0: von der gemerkten Stelle der Liste an der Reihe nach, Lieder ohne Schalter für den Ort
//   werden übersprungen, nach 26 Versuchen bleibt die Musik aus. Kein Zufall. Sonderfall 99: ein gewähltes Lied
//   (Probehören im Optionsmenü).
// Annahme: eine gemeinsame Stelle für Menü und Rennen (im Spiel ein Feld des Musikstroms, +0xf8).
#include <array>
#include <cstdint>

#include "audio/game_sounds.h"

namespace nfsu::audio {

enum class SongMode : uint8_t { Off = 0, Menu = 1, Race = 2, All = 3 };
enum class MusicContext { Menu, Race };

struct PlaylistEntry {
    int song = 0;  // 0..25, Strom = song_stream_index(song)
    SongMode mode = SongMode::Off;
};

class MusicPlaylist {
public:
    MusicPlaylist();  // Vorgabe des Spiels

    // Eintrag an der Stelle position (0..25) in Abspielreihenfolge.
    const PlaylistEntry& entry(int position) const { return entries_.at(static_cast<size_t>(position)); }
    SongMode mode(int song) const;
    void set_mode(int song, SongMode mode);
    // Reihenfolge ändern: Eintrag von Stelle from an die Stelle to schieben.
    void move(int from, int to);

    // Nächstes Lied für den Ort, -1 wenn keines eingeschaltet ist.
    int next(MusicContext context);

private:
    std::array<PlaylistEntry, kSongCount> entries_{};
    int position_ = 0;
};

}  // namespace nfsu::audio
