#pragma once
// Wo im Spielverzeichnis welcher Ton liegt. Quelle: Caliko06 docs/re/sound.md, Namensauflöser
// EAXAemsManager::SetCurrentBankPath 0x521c80 (Namen 0x6f7f10.., Verzeichnisse 0x6f7eb0) und
// Liedwahl 0x53c3a0.
#include <string>

#include "audio/race_sounds.h"
#include "core/song_list.h"

namespace nfsu::audio {

// Musik: 27 Ströme. Strom 0 (30 s) gehört zu keinem Lied; Lied k (0..25) ist Strom k + 1 (0x53c3a0).
// Laut Liedtabelle 0x6f4d08 sind Lieder 0..18 für das Rennen ("IG"), 19..25 für die Menüs ("FE").
// Anzahl und Grenze: core/song_list.h.
constexpr int song_stream_index(int song) {
    return song + 1;
}
std::string music_bank_path(const std::string& game_dir);  // SNDSTREAMS/STRM_Music_UG0_MB.ast

// Weitere Strombänke (Umgebung, Sonderströme, Sprache je Sprache, z. B. "German").
std::string ambience_stereo_path(const std::string& game_dir);                           // 320 Ströme, 24 kHz Stereo
std::string ambience_mono_path(const std::string& game_dir);                             // 102 Ströme, 24 kHz Mono
std::string special_stream_path(const std::string& game_dir);                            // 33 Ströme, 24 kHz
std::string speech_bank_path(const std::string& game_dir, const std::string& language);  // 277 Ströme

// The speech bank of a language; without it the English one, without that the one the copy has.
std::string installed_speech_bank(const std::string& game_dir, const std::string& language = "English");

// Motor: 4 Familien (Car_0..3) x 4 Ausbaustufen (Eng_UG_0..3), je eine ENG- und eine EXH-Bank mit vier
// einkanaligen Schleifen von rund 1,5 s (Klassen 12/13 im Namensauflöser: C<A>U<B>_M0_ENG_MB).
std::string engine_bank_path(const std::string& game_dir, int family, int level);
std::string exhaust_bank_path(const std::string& game_dir, int family, int level);

// Familie eines Autos nach Fahrzeugindex (RideInfo+0): Tabelle 0x6f8100 über den Schalter 0x520320.
// Caliko06 markiert die Zuordnung als I (Schalterbytes nicht einzeln gelesen). -1 bei unbekanntem Index.
int engine_family_for_car(int car_index);

// Was am Auto die Wahl der Bänke bestimmt (Stufen 0..3 wie UpgradeSpec::level).
struct RaceCarSound {
    int car_index = 0;      // RideInfo+0, für die Motorfamilie
    int engine_level = 0;   // Pfad 2
    int nitrous_level = 0;  // Pfad 4
    int tyre_level = 0;     // Pfad 7
    bool drift = false;     // Driftrennen: eigene Reifenbänke
    int turbo_level = 0;    // Pfad 3
    int turbo_brand = 0;    // brand of the turbo, NN of the language text BRAND_NN; 0 = none bought
};
// The brand the shop offers first for every turbo level (FrontB chunk 0x34a0a, path 3). It stands for a turbo nobody
// chose a brand for: saves from before the brand page and the levels of -tune.
constexpr int kFirstTurboBrand = 22;
// RaceCarSound::turbo_brand of a car: chosen is Career::turbo_brand or Garage::turbo_brands, 0 = none.
constexpr int fitted_turbo_brand(int turbo_level, int chosen) {
    if (turbo_level <= 0) return 0;
    return chosen != 0 ? chosen : kFirstTurboBrand;
}
// Bänke eines Rennens nach der Namenstabelle 0x6f7f60 (Schalten SML, MED, MED, LRG je Motorstufe; Reifen
// SKID_PAV bzw. SKIDS_DRIFT, ab Stufe 2 die "2"; Nitro 00 bis Stufe 1, sonst 01). Der Fahrtwind nimmt WIND_00
// (wann das Spiel WIND_01 lädt, ist offen).
BankPaths race_sound_paths(const std::string& game_dir, const RaceCarSound& car);
// The programs in the banks of the wind, the hits, the tyres, the scraping, the turbo and the road. One that cannot be
// read is left out, with a line in the log.
RaceSoundRules load_race_sound_rules(const BankPaths& paths);
// Only the menu sounds (FE_COMMON, and FE_MB for garage and car choice).
BankPaths menu_sound_paths(const std::string& game_dir);

}  // namespace nfsu::audio
