// Menu speech (engine/audio/speech.h). Apart from speech_original_table the tables here are made up for the test.
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "audio/game_sounds.h"
#include "audio/speech.h"
#include "check.h"
#include "core/file.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::frontend::FrontEndFlow;
using nfsu::frontend::MenuKey;
using nfsu::test::check;

NFSU_TEST(speech_table) {
    const SpeechTable table = SpeechTable::parse("# comment\nlines 2 3\r\n\nbriefing 7 1\nrival 7 -1\n");
    check(table.lines == std::vector<int>{2, 3}, "lines per event");
    check(table.cues.at("briefing 7") == 1 && table.cues.at("rival 7") == -1, "cues");
    for (const char* bad : {"lines 2 x\n", "briefing 7\n"}) {
        bool thrown = false;
        try {
            SpeechTable::parse(bad);
        } catch (const std::runtime_error&) {
            thrown = true;
        }
        check(thrown, std::string("a malformed line throws: ") + bad);
    }
}

NFSU_TEST(speech_picker) {
    SpeechTable table;
    table.lines.assign(90, 0);
    table.lines[0] = 2;
    table.lines[1] = 3;
    table.lines[0x59] = 4;
    table.cues = {{"briefing 7", 1}, {"rival 7", 2}, {"cover 0000abcd", -1}, {"screen x", 5}};
    SpeechPicker picker(table);
    check(picker.stream_count() == 9, "stream count");
    SpeechLine line;
    for (int round = 0; round < 3; ++round) {
        std::set<int> streams;
        for (int i = 0; i < 3 && picker.pick("briefing 7", line); ++i) streams.insert(line.stream);
        check(streams == std::set<int>{2, 3, 4}, "every line of the event once before one repeats");
    }
    check(picker.pick("rival 7", line) && line.event == 0x59 && line.stream == 7, "a fixed line of event 0x59");
    check(picker.pick("cover 0000abcd", line) && line.event == 0x59 && line.stream >= 5, "a random line of 0x59");
    check(!picker.pick("screen x", line) && !picker.pick("briefing 8", line), "no line, no speech");
}

NFSU_TEST(speech_original_table) {
    const SpeechTable& table = original_speech_table();
    check(table.lines.size() == 95 && SpeechPicker(table).stream_count() == 277, "95 events with 277 lines");
    // Every cue of the table gives a line.
    SpeechPicker picker(table);
    SpeechLine line;
    size_t spoken = 0;
    for (const auto& [cue, value] : table.cues) spoken += picker.pick(cue, line) ? 1 : 0;
    check(!table.cues.empty() && spoken == table.cues.size(), "every cue has a line");
}

NFSU_TEST_DATA(speech_player) {
    auto bank = std::make_shared<StreamBank>(installed_speech_bank(game_dir));
    check(bank->count() == 277, "277 speech streams");
    const SpeechTable table = SpeechTable::parse("lines 200 77\nbriefing 1 0\nresult 1 1\n");
    Mixer mixer(44100);
    SpeechPlayer player(mixer, SpeechPicker(table), bank);
    check(player.say("briefing 1") && player.say("result 1") && !player.say("screen y"), "say");
    std::vector<int16_t> out(2 * 4410);
    player.update();
    mixer.render(out.data(), 4410);
    check(mixer.voice_count() == 1, "one line at a time");
    player.leave_screen();
    check(player.busy(), "the line after a race stays");
    player.update();
    mixer.render(out.data(), 4410);
    bool heard = false;
    for (const int16_t s : out) heard = heard || s != 0;
    check(heard, "the line is in the mix");
    // 277 lines of the original are all shorter than a minute.
    for (int i = 0; i < 600 && player.busy(); ++i) {
        mixer.render(out.data(), 4410);
        player.update();
    }
    check(!player.busy(), "the line ends");
}

NFSU_TEST_DATA(speech_screen_cues) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    career.new_game("MIATA");
    flow.set_career(&career);
    flow.take_speech_cues();
    flow.open_underground_menu();
    std::vector<std::string> cues = flow.take_speech_cues();
    check(cues.size() >= 2 && cues[0] == "leave" && cues[1].compare(0, 7, "screen ") == 0, "a career screen speaks");

    for (int i = 0; i < 12 && flow.screen() != FrontEndFlow::Screen::UgBriefing; ++i) flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::UgBriefing, "briefing reached");
    cues = flow.take_speech_cues();
    bool briefing = false;
    for (const std::string& cue : cues) briefing = briefing || cue.compare(0, 9, "briefing ") == 0;
    check(briefing, "the briefing speaks for its event");

    check(!career.speech_heard("MU_UG_MapScreen.fng"), "not heard yet");
    career.mark_speech_heard("MU_UG_MapScreen.fng");
    Career loaded(load_career_events(frontb), load_upgrade_prices(frontb));
    check(loaded.load(career.save()) && loaded.speech_heard("MU_UG_MapScreen.fng"), "heard lines are saved");
}
