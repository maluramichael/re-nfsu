#pragma once
// Wo im Spielverzeichnis welcher Ton liegt. Quelle: Caliko06 docs/re/sound.md, Namensauflöser
// EAXAemsManager::SetCurrentBankPath 0x521c80 (Namen 0x6f7f10.., Verzeichnisse 0x6f7eb0) und
// Liedwahl 0x53c3a0.
#include <string>

namespace nfsu::audio {

// Musik: 27 Ströme. Strom 0 (30 s) gehört zu keinem Lied; Lied k (0..25) ist Strom k + 1 (0x53c3a0).
// Laut Liedtabelle 0x6f4d08 sind Lieder 0..18 für das Rennen ("IG"), 19..25 für die Menüs ("FE").
constexpr int kSongCount = 26;
constexpr int kFirstMenuSong = 19;
constexpr int song_stream_index(int song) {
    return song + 1;
}
std::string music_bank_path(const std::string& game_dir);  // SNDSTREAMS/STRM_Music_UG0_MB.ast

// Weitere Strombänke (Umgebung, Sonderströme, Sprache je Sprache, z. B. "German").
std::string ambience_stereo_path(const std::string& game_dir);                           // 320 Ströme, 24 kHz Stereo
std::string ambience_mono_path(const std::string& game_dir);                             // 102 Ströme, 24 kHz Mono
std::string special_stream_path(const std::string& game_dir);                            // 33 Ströme, 24 kHz
std::string speech_bank_path(const std::string& game_dir, const std::string& language);  // 277 Ströme

// Motor: 4 Familien (Car_0..3) x 4 Ausbaustufen (Eng_UG_0..3), je eine ENG- und eine EXH-Bank mit drei
// einkanaligen Schleifen von rund 1,5 s (Klassen 12/13 im Namensauflöser: C<A>U<B>_M0_ENG_MB).
std::string engine_bank_path(const std::string& game_dir, int family, int level);
std::string exhaust_bank_path(const std::string& game_dir, int family, int level);

// Familie eines Autos nach Fahrzeugindex (RideInfo+0): Tabelle 0x6f8100 über den Schalter 0x520320.
// Caliko06 markiert die Zuordnung als I (Schalterbytes nicht einzeln gelesen). -1 bei unbekanntem Index.
int engine_family_for_car(int car_index);

}  // namespace nfsu::audio
