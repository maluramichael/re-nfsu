#pragma once
// EA Trax: Titel und Interpret je Lied. Sie stehen nur in der Exe; die Sprachdateien nennen die Lieder im Abspann
// anders und ohne Liednummer. Album und Ort ("IG"/"FE", hier kFirstMenuSong) stehen in derselben Tabelle.

namespace nfsu::audio {

struct SongInfo {
    const char* title = "";  // mit den Anführungszeichen, die das Spiel mit anzeigt
    const char* artist = "";
};

// Lied 0..25 aus der Liedtabelle 0x6f4d08 (Speed.exe 1.4); außerhalb zwei leere Texte.
const SongInfo& song_info(int song);

}  // namespace nfsu::audio
