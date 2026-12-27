// Which language a run plays in (core/language.h), the ini key and the files that follow from it.
#include <algorithm>
#include <string>
#include <vector>

#include "assets/track_data.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "core/language.h"
#include "frontend/feng_hash.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "media/movie_names.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

// A game folder with the given text files and speech banks, empty files are enough.
struct Copy {
    TempFolder root{"nfsu_test_language"};
    std::string texts = root.file("Languages"), speech = root.file("SpeechStreams");
    std::vector<std::string> written;

    Copy(const std::vector<std::string>& languages, const std::vector<std::string>& spoken) {
        make_directory(texts);
        make_directory(speech);
        for (const std::string& l : languages) add(path_join(texts, l + ".bin"));
        for (const std::string& l : spoken) add(path_join(speech, "STRM_" + l + "_Speech_MB.ast"));
    }
    ~Copy() {
        for (const std::string& f : written) remove_file(f);
        remove_directory(texts);
        remove_directory(speech);
    }
    Copy(const Copy&) = delete;
    Copy& operator=(const Copy&) = delete;
    Copy(Copy&&) = delete;
    Copy& operator=(Copy&&) = delete;

    void add(const std::string& path) {
        write_text_file(path, "x");
        written.push_back(path);
    }
    std::string picked(const std::string& setting, const std::string& registry) const {
        return pick_language(root.path(), setting, registry).name;
    }
};

}  // namespace

NFSU_TEST(language_of_the_copy) {
    const Copy german({"English", "German", "French"}, {"German"});
    check(german.picked("auto", "") == "German", "without a registry entry the speech bank names the language");
    check(german.picked("auto", "French") == "French", "the registry entry of the original wins over the files");
    check(german.picked("auto", "English US") == "English", "registry value of an American copy");
    check(german.picked("English", "German") == "English", "the setting wins over everything");
    check(german.picked("Italian", "") == "German", "a language without its text file is passed over");

    const Copy english({"English", "German"}, {"English", "German"});
    check(english.picked("auto", "") == "English", "with English speech in the copy nothing changes");
    const Copy bare({}, {});
    check(bare.picked("auto", "Klingon") == "English", "English as the last resort");
}

NFSU_TEST(language_setting) {
    check(find_language("german") && std::string(find_language("GERMAN")->name) == "German", "any case");
    check(std::string(find_language("Chinese (Traditional)")->name) == "Chinese", "registry value with a suffix");
    check(!find_language("auto") && !find_language(""), "auto and nothing name no language");

    Settings s;
    check(s.language == "auto", "default");
    parse_settings("language = french\n", s);
    check(s.language == "French", "read from the ini");
    parse_settings("language = Klingon\n", s);
    check(s.language == "French", "an unknown value changes nothing");
    check(format_settings(s).find("language = French\n") != std::string::npos, "written back");
    parse_settings("language = auto\n", s);
    check(s.language == "auto", "back to the copy");
}

NFSU_TEST_DATA(language_texts_of_the_copy) {
    const auto table = [&](const std::string& name) {
        return frontend::LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/" + name + ".bin")));
    };
    const auto fonts = [&](const std::string& name) {
        return frontend::load_fonts(ChunkFile::load(path_join(game_dir, "Languages/" + name + ".bin")));
    };
    for (const GameLanguage& l : game_languages()) {
        const std::string name = l.name;
        if (name == "Chinese") continue;  // a placeholder in a Western copy
        check(table(name).filled(), name + " has its texts");
        for (const char* font : {"ConduitMdITC_TT14i", "ConduitMdITC_TT21i"}) {
            // TT21i of the Western languages lies in GLOBALA.BUN, Korean brings its own for both.
            if (name != "Korean" && std::string(font) == "ConduitMdITC_TT21i") continue;
            check(frontend::find_font(fonts(name), frontend::feng_hash(font)) != nullptr, name + " " + font);
        }
    }
}

// Every film the career events name has a file in the language of the copy.
NFSU_TEST_DATA(language_event_films) {
    const GameLanguage& language = pick_language(game_dir, "auto", "");
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CareerEvent> events = load_career_events(frontb);
    check(!events.empty(), "career events loaded");
    for (const CareerEvent& event : events)
        for (const std::string& name : {event.movie_before, event.movie_won}) {
            if (name.empty()) continue;
            bool found = false;
            std::string tried;
            for (const std::string& suffix : {std::string(), std::string("_S")})
                for (const std::string& file : media::movie_name_candidates(name + suffix, language)) {
                    found = found || file_exists(path_join(game_dir, "Movies/" + file + ".mad"));
                    tried += file + " ";
                }
            if (!found) check(false, "film " + name + " of event " + std::to_string(event.id) + ", tried " + tried);
        }
}

NFSU_TEST(language_movies) {
    const GameLanguage& german = *find_language("German");
    const auto first = [&](const std::string& name) { return media::movie_name_candidates(name, german).front(); };
    check(first("logo_eng") == "logo_ger", "logo of the language");
    check(first("eng_drag") == "ger_drag", "drag tutorial of the language");
    check(first("02_FAN_S") == "GR02FANS" && first("drift") == "GR_drift", "tagged story films first");
    check(media::movie_name_candidates("01_DAY").front() == "01_DAY", "English takes the plain name first");
    const auto swedish = media::movie_name_candidates("01_DAY", *find_language("Swedish"));
    check(swedish.front() == "01_DAY" && std::find(swedish.begin(), swedish.end(), "GR01_DAY") != swedish.end(),
          "a language without films takes the English ones, then any");
}

}  // namespace nfsu::test
