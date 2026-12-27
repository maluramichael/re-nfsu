// Subtitles of the movies (chunk 0x39010) and the order of movie and briefing.
#include <algorithm>
#include <string>
#include <vector>

#include "assets/movie_subtitles.h"
#include "check.h"
#include "core/file.h"
#include "core/language.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

NFSU_TEST(movie_subtitle_format) {
    // One entry "A_b", two lines: after second 2 label 11, after second 5 label 22.
    std::vector<uint8_t> raw;
    const auto put = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) raw.push_back(uint8_t(v >> (8 * i)));
    };
    for (const uint32_t v : {1u, 2u, 2u, 5u, 11u, 22u}) put(v);
    for (const char c : {'A', '_', 'b', '\0'}) raw.push_back(uint8_t(c));
    const std::vector<MovieSubtitles> all = parse_movie_subtitles({raw.data(), raw.size()});
    const MovieSubtitles* s = find_subtitles(all, "a_B");
    check(s && s->lines.size() == 2 && !find_subtitles(all, "A_"), "entry found in any case, no prefix match");
    if (!s) return;
    check(subtitle_at(*s, 2.0) == 0 && subtitle_at(*s, 2.1) == 11 && subtitle_at(*s, 9.0) == 22,
          "a line shows once the movie is past its second");

    std::string shown;
    for (const GameLanguage& l : game_languages())
        if (shows_movie_subtitles(l)) shown += std::string(l.name) + " ";
    check(shown == "Dutch Swedish Korean Chinese ", "languages with subtitles: " + shown);
}

NFSU_TEST_DATA(movie_subtitle_line) {
    std::vector<MovieSubtitles> all;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    frontb.walk([&](const Chunk& c, int) {
        if (c.id == 0x00039010) all = parse_movie_subtitles(c.payload);
    });
    check(all.size() == 20, "20 movies in the chunk: " + std::to_string(all.size()));
    const MovieSubtitles* s = find_subtitles(all, "05_ENG");
    check(s && s->lines.size() == 2, "05_ENG has two lines");
    if (!s) return;
    const uint32_t label = subtitle_at(*s, 7.5);
    check(label == 0x22c841ef && subtitle_at(*s, 6.5) == 0, "first line of 05_ENG from second 7");
    const LanguageTable dutch = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/Dutch.bin")));
    const std::u16string* text = dutch.find(label);
    check(text && !text->empty(), "Dutch text of that line: " + (text ? to_utf8(*text) : std::string("missing")));
}

// Events 7, 15 and 92: the map shows the movie before the briefing. Others show theirs after it.
NFSU_TEST_DATA(movie_order_around_briefing) {
    for (const uint32_t id : {7u, 15u, 78u, 92u}) {
        const std::string what = "event " + std::to_string(id);
        FrontEndFlow flow = FrontEndFlow::load(game_dir);
        Career career(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
        flow.set_career(&career);
        flow.set_skip_prolog(true);
        flow.press(MenuKey::Up);
        flow.press(MenuKey::Accept);
        for (int round = 0; round < 200; ++round) {
            career.refresh_open_events();
            const std::vector<uint32_t> open = career.open_events();
            if (std::find(open.begin(), open.end(), id) != open.end()) break;
            for (const uint32_t other : open) career.win_event(other, 1);
        }
        flow.press(MenuKey::Accept);  // RACE MAP
        for (int step = 0; step < 20 && flow.map_event() != id; ++step) flow.press(MenuKey::Right);
        check(flow.map_event() == id, what + " on the map");
        flow.press(MenuKey::Accept);
        check(flow.screen() == FrontEndFlow::Screen::UgBriefing, what + ": briefing");
        const CareerEvent* e = career.event(id);
        const std::optional<MenuMovie> movie = flow.take_movie_request();
        check(e && !e->movie_before.empty(), what + " has a movie");
        if (!e) continue;
        if (id == 78)
            check(!movie && movie_before_race(*e) == e->movie_before, what + ": movie after the briefing");
        else
            check(movie && movie->name == e->movie_before && movie->briefing == id && movie_before_race(*e).empty(),
                  what + ": movie before the briefing, none before the race");
        // The way back from the movie: a new menu opens the briefing of that event again.
        flow.press(MenuKey::Back);
        flow.open_briefing(id);
        check(flow.screen() == FrontEndFlow::Screen::UgBriefing, what + ": briefing reopened");
        flow.press(MenuKey::Back);
        check(flow.map_event() == id, what + ": back on the map at the same event");
    }
}

// T in the quick race mode list: the explainer of drag or drift, and back to that entry. Other modes have none.
NFSU_TEST_DATA(movie_explainers) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.press(MenuKey::Accept);  // QUICK RACE
    check(flow.screen() == FrontEndFlow::Screen::ModeSelect, "mode list");
    const auto after_t = [&] {
        flow.press(MenuKey::Tutorial);
        const std::optional<MenuMovie> movie = flow.take_movie_request();
        return movie && movie->tutorial ? movie->name : std::string();
    };
    std::string shown;
    for (int i = 0; i < 4; ++i) {
        shown += "[" + after_t() + "]";
        flow.press(MenuKey::Down);
    }
    check(shown == "[][][eng_drag][drift]", "circuit, sprint, drag, drift: " + shown);
    flow.press(MenuKey::Back);
    flow.open_mode_list("eng_drag");
    check(flow.screen() == FrontEndFlow::Screen::ModeSelect && after_t() == "eng_drag", "back on DRAG");
}
