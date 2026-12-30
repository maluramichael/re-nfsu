// Movie sound in the real game flow: starts the real program hidden with the intro on and reads from its log how much
// sound reached the mixer. The decoder tests (test_movie.cpp) stay green when the game never starts the sound.
// Not on Windows: hidden runs mix without an output device elsewhere, DirectSound would be audible.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/career.h"
#include "hidden_game.h"

namespace nfsu::test {
NFSU_TEST_DATA(movie_sound_in_real_game_flow) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("nfsu_movie_flow_" + std::to_string(getpid()));
    double given = 0, mixed = 0, peak = 0;
    bool found = false;
    {
        // The normal start with the intro. -showcase-sound keeps the mixer running in a hidden run.
        const HiddenGame game(dir, {"-data", game_dir, "-background", "-intro", "-showcase-sound", "-quit",
                                    std::to_string(kLongestWait.count())});
        if (wait_for_logs({&game}, "Film: sound "))
            found = std::sscanf(game.logged("Film: sound ").c_str(), "%lf s given, %lf s mixed, peak %lf", &given,
                                &mixed, &peak) == 3;
    }
    std::printf("     first intro movie: %.1f s given, %.1f s mixed, peak %.3f\n", given, mixed, peak);
    check(found, "the first intro movie starts its sound");
    check(given > 1 && mixed > given - 0.5, "the whole sound of the movie goes through the mixer");
    check(peak > 0.05, "and it is audible at the default volumes");
}

// The movie before the first visit of the career garage: hub, movie, garage, and the visit is in the save game.
NFSU_TEST_DATA(garage_movie_in_real_game_flow) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("nfsu_garage_movie_" + std::to_string(getpid()));
    fs::create_directories(dir);
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    career.new_game("GOLF", 1, 9500);
    const fs::path save = dir / "career.txt";
    std::ofstream(save, std::ios::binary) << career.save();

    const HiddenGame game(dir, {"-data", game_dir, "-background", "-mute", "-mode", "menu", "-career", save.string(),
                                "-keys", "up,accept,down,accept", "-fixed-dt", "0.0333", "-turbo", "-shot",
                                (dir / "shot.bmp").string(), "-shot-at", "60"});
    // The picture is the last thing the game does, so the save game is written by then.
    check(wait_for_logs({&game}, "Bild "), "the program goes into the garage and takes its picture");
    std::ifstream log(dir / "nfsu.log");
    int movie = 0, garage = 0, at = 0;
    for (std::string line; std::getline(log, line);) {
        ++at;
        if (!movie && line.find("Film: ") != std::string::npos &&
            (line.find("04GUM") != std::string::npos || line.find("04_GUM") != std::string::npos))
            movie = at;
        if (line.find("Frontend: MU_Garage.fng") != std::string::npos) garage = at;
    }
    log.close();
    Career after(load_career_events(frontb), load_upgrade_prices(frontb));
    std::ifstream saved(save, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
    saved.close();
    check(movie > 0 && garage > movie, "the movie plays, then the garage opens");
    check(after.load(text) && after.garage_movie_seen(), "the visit is in the save game");
}

}  // namespace nfsu::test
