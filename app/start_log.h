#pragma once
// The head of nfsu.log, what a report of a player needs: version, system, edition of the game data, and after it one
// line for every step of the start, so a log that ends early names the last step reached.
#include <string>

namespace nfsu::app {

[[nodiscard]] std::string program_line(const std::string& version);
// Which copy this is: the speech and movies it has and the texts it lacks, or the needed file that is missing.
[[nodiscard]] std::string game_data_line(const std::string& data_dir);
void log_start_step(const char* step);

}  // namespace nfsu::app
