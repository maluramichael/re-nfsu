#include "audio/game_sounds.h"

#include <stdexcept>

#include "core/file.h"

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

}  // namespace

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
