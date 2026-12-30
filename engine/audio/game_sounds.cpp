#include "audio/game_sounds.h"

#include <algorithm>
#include <exception>
#include <stdexcept>

#include "core/file.h"
#include "core/log.h"

namespace nfsu::audio {
namespace {

std::string car_dir(const std::string& game_dir, int family, int level) {
    if (family < 0 || family > 3 || level < 0 || level > 3)
        throw std::out_of_range("Motorbank: Familie und Stufe müssen 0..3 sein");
    return path_join(path_join(path_join(game_dir, "Sound"), "CAR_" + std::to_string(family)),
                     "ENG_UG_" + std::to_string(level));
}

std::string car_bank(const std::string& game_dir, int family, int level, const char* kind) {
    return path_join(car_dir(game_dir, family, level),
                     "C" + std::to_string(family) + "U" + std::to_string(level) + "_M0_" + kind + "_MB.abk");
}

std::string streams(const std::string& game_dir, const char* file) {
    return path_join(path_join(game_dir, "SNDSTREAMS"), file);
}

std::string bank_file(const std::string& game_dir, const char* folder, const std::string& file) {
    return path_join(path_join(path_join(game_dir, "Sound"), folder), file);
}

// Variant of the turbo bank per brand. The shop notes 0 to 4 for the brand when it is bought (0x50bce3), the race takes
// at most 3 (0x51e2f3) as the row of the name table 0x6f8090: plain, A, B, C. No brand and any other one: plain.
const char* turbo_variant(int brand) {
    switch (brand) {
        case 20:
            return "A";
        case 22:
            return "B";
        case 46:
        case 50:
            return "C";
        default:
            return "";
    }
}

}  // namespace

BankPaths menu_sound_paths(const std::string& game_dir) {
    BankPaths p;
    p[static_cast<size_t>(Bank::Common)] = bank_file(game_dir, "GLOBAL", "FE_COMMON_MB.abk");
    p[static_cast<size_t>(Bank::FrontEnd)] = bank_file(game_dir, "FE", "FE_MB.abk");
    return p;
}

BankPaths race_sound_paths(const std::string& game_dir, const RaceCarSound& car) {
    BankPaths p = menu_sound_paths(game_dir);
    const int family = (std::max)(0, engine_family_for_car(car.car_index));
    const int engine = std::clamp(car.engine_level, 0, 3);
    const char* const shift[4] = {"SHIFTING_SML_MB.abk", "SHIFTING_MED_MB.abk", "SHIFTING_MED_MB.abk",
                                  "SHIFTING_LRG_MB.abk"};
    const auto set = [&p](Bank bank, std::string path) { p[static_cast<size_t>(bank)] = std::move(path); };
    set(Bank::Shift, path_join(car_dir(game_dir, family, engine), shift[engine]));
    set(Bank::Skid,
        bank_file(game_dir, "SKIDS",
                  std::string(car.drift ? "SKIDS_DRIFT" : "SKID_PAV") + (car.tyre_level >= 2 ? "2" : "") + "_MB.abk"));
    set(Bank::Wind, bank_file(game_dir, "IG_GLOBAL", "WIND_00_MB.abk"));
    set(Bank::Impact, bank_file(game_dir, "IG_GLOBAL", "IMPACT_MB.abk"));
    set(Bank::Scrape, bank_file(game_dir, "IG_GLOBAL", "SCRAPE_MB.abk"));
    set(Bank::Road, bank_file(game_dir, "IG_GLOBAL", "ROADNOISE_00_MB.abk"));
    const char* const turbo[4] = {"TURBO_00", "TURBO_00", "TURBO_01", "TURBO_02"};
    set(Bank::Turbo,
        bank_file(game_dir, "TURBO",
                  std::string(turbo[std::clamp(car.turbo_level, 0, 3)]) + turbo_variant(car.turbo_brand) + "_MB.abk"));
    set(Bank::Exhaust,
        path_join(car_dir(game_dir, family, engine), engine >= 2 ? "Sparkchatter_01.abk" : "Sparkchatter_00.abk"));
    set(Bank::Street, bank_file(game_dir, "IG_GLOBAL", "ENV_COMMON_MB.abk"));
    set(Bank::Nitrous, bank_file(game_dir, "NOS", car.nitrous_level >= 2 ? "Nitrous_01_MB.abk" : "Nitrous_00_MB.abk"));
    return p;
}

RaceSoundRules load_race_sound_rules(const BankPaths& paths) {
    const auto load = [&](Bank bank, const char* sound_class, size_t nth = 0) -> std::shared_ptr<const SoundPatch> {
        try {
            return SoundPatch::load(paths[static_cast<size_t>(bank)], sound_class, nth);
        } catch (const std::exception& e) {
            log_line("Race sounds: %s", e.what());
            return nullptr;
        }
    };
    return {load(Bank::Wind, "FX_WIND"),
            load(Bank::Impact, "IMPACT_WORLD"),
            load(Bank::Impact, "IMPACT_SMOKABLE"),
            load(Bank::Skid, "FX_SKID"),
            load(Bank::Scrape, "SCRAPE_WORLD"),
            load(Bank::Turbo, "FX_TURBO_01"),
            {load(Bank::Road, "FX_ROADNOISE", 0), load(Bank::Road, "FX_ROADNOISE", 1)}};
}

std::string music_bank_path(const std::string& game_dir) {
    return streams(game_dir, "STRM_Music_UG0_MB.ast");
}
std::string ambience_stereo_path(const std::string& game_dir) {
    return streams(game_dir, "STRM_AMB_Stereo_MB.ast");
}
std::string ambience_mono_path(const std::string& game_dir) {
    return streams(game_dir, "STRM_AMB_MonoPoint_MB.ast");
}
std::string special_stream_path(const std::string& game_dir) {
    return streams(game_dir, "STRM_SpecialStream_MB.ast");
}

std::string speech_bank_path(const std::string& game_dir, const std::string& language) {
    return path_join(path_join(game_dir, "SpeechStreams"), "STRM_" + language + "_Speech_MB.ast");
}

std::string installed_speech_bank(const std::string& game_dir, const std::string& language) {
    std::string path = speech_bank_path(game_dir, language);
    if (file_exists(path)) return path;
    path = speech_bank_path(game_dir, "English");
    if (file_exists(path)) return path;
    const std::string folder = path_join(game_dir, "SpeechStreams");
    const std::vector<DirEntry> others = list_directory(folder, "STRM_*_Speech_MB.ast");
    return others.empty() ? path : path_join(folder, others.front().name);
}

std::string engine_bank_path(const std::string& game_dir, int family, int level) {
    return car_bank(game_dir, family, level, "ENG");
}

std::string exhaust_bank_path(const std::string& game_dir, int family, int level) {
    return car_bank(game_dir, family, level, "EXH");
}

int engine_family_for_car(int car_index) {
    // Caliko06 sound.md Abschnitt 4 "Bank choice": Fahrzeugindex -> Familie, Tabelle 0x6f8100.
    static const int kFamily[20] = {2, 0, 0, 0, 0, 0, 2, 2, 1, 3, 2, 2, 3, 2, 2, 3, 1, 0, 2, 1};
    return car_index >= 0 && car_index < 20 ? kFamily[car_index] : -1;
}

}  // namespace nfsu::audio
