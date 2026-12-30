#include "start_log.h"

#include "config/game_folder.h"
#include "core/file.h"
#include "core/language.h"
#include "core/log.h"
#include "platform/system_name.h"

namespace nfsu::app {
namespace {

void append(std::string& list, const std::string& item) {
    if (!list.empty()) list += ", ";
    list += item;
}

}  // namespace

std::string program_line(const std::string& version) {
    return "nfsu " + version + " on " + system_name();
}

std::string game_data_line(const std::string& data_dir) {
    const GameFolderCheck check = check_game_folder(data_dir);
    if (!check.ok) return "Game data: " + data_dir + ", " + check.missing + " is missing or empty";
    std::string speech, no_texts;
    for (const GameLanguage& l : game_languages()) {
        const std::string name = l.name;
        if (file_exists(path_join(data_dir, "SpeechStreams\\STRM_" + name + "_Speech_MB.ast"))) append(speech, name);
        if (!file_exists(path_join(data_dir, "Languages\\" + name + ".bin"))) append(no_texts, name);
    }
    const size_t movies = list_directory(path_join(data_dir, "Movies"), "*.mad").size();
    return "Game data: " + data_dir + ", speech " + (speech.empty() ? "none" : speech) + ", " + std::to_string(movies) +
           " movies, texts missing: " + (no_texts.empty() ? "none" : no_texts);
}

void log_start_step(const char* step) {
    log_line("Start: %s", step);
}

}  // namespace nfsu::app
