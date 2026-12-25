#pragma once
// Menu speech of the original (Caliko06 docs/re/sound.md section 6): SpeechStreams holds 277 lines, grouped into
// events; a line is stream sum(lines of the earlier events) + line (0x539b10). Speed.exe speaks only in its menus,
// never during a race (docs/module-audio.md "Speech"). Which menu situation asks for which event is data of
// Speed.exe (speech_data.cpp).
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"

namespace nfsu::audio {

// A cue is "<kind> <key>", for example "briefing 27" or "screen MU_Garage.fng". For the kinds "rival" and "cover"
// the table value is a line of the event with the fixed lines (0x59), -1 meaning a random one; for every other kind
// it is an event.
struct SpeechTable {
    std::vector<int> lines;           // lines per event
    std::map<std::string, int> cues;  // cue -> value

    // Text form: "lines n n n ..." and one "<kind> <key> <value>" per line, "#" starts a comment.
    // Throws std::runtime_error on a malformed line.
    static SpeechTable parse(const std::string& text);
};

// The table of Speed.exe (speech_data.cpp).
const SpeechTable& original_speech_table();

struct SpeechLine {
    int event = -1;
    int line = 0;
    int stream = -1;
    bool stays = false;  // survives leaving the screen: the line after a won race
};

// Turns cues into lines. A line is chosen at random and not repeated until all lines of its event were heard
// (0x5396a0).
class SpeechPicker {
public:
    explicit SpeechPicker(SpeechTable table, uint32_t seed = 1);
    // false: the table has nothing for this cue.
    bool pick(const std::string& cue, SpeechLine& out);
    int stream_count() const;  // streams the speech bank must have

private:
    int random_line(int event);

    SpeechTable table_;
    std::map<int, std::vector<bool>> heard_;  // per event
    uint32_t state_;
};

// Speaks cues one after the other on the Speech group of the mixer.
class SpeechPlayer {
public:
    // bank must hold table.stream_count() streams; mixer must outlive the player.
    SpeechPlayer(Mixer& mixer, SpeechPicker picker, std::shared_ptr<StreamBank> bank);
    ~SpeechPlayer() { stop(); }
    SpeechPlayer(const SpeechPlayer&) = delete;
    SpeechPlayer& operator=(const SpeechPlayer&) = delete;
    SpeechPlayer(SpeechPlayer&&) = delete;
    SpeechPlayer& operator=(SpeechPlayer&&) = delete;

    // Queues the line of a cue. false: the table has nothing for it.
    bool say(const std::string& cue);
    // Each frame: reports a finished line and starts the next one.
    void update();
    // Cuts the running line and forgets the queue.
    void stop();
    // The same for the lines that belong to the screen being left.
    void leave_screen();
    bool busy() const { return voice_ || !queue_.empty(); }

private:
    void report();

    Mixer& mixer_;
    SpeechPicker picker_;
    std::shared_ptr<StreamBank> bank_;
    std::vector<SpeechLine> queue_;
    std::shared_ptr<Voice> voice_;
    SpeechLine current_;
};

}  // namespace nfsu::audio
