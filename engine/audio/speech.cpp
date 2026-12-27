#include "audio/speech.h"

#include <algorithm>
#include <numeric>
#include <sstream>
#include <stdexcept>

#include "core/log.h"

namespace nfsu::audio {
namespace {

constexpr int kFixedLineEvent = 0x59;  // 0x51c830: this event takes the line from a second table

bool names_a_line(const std::string& cue) {
    return cue.compare(0, 6, "rival ") == 0 || cue.compare(0, 6, "cover ") == 0;
}

void parse_line(const std::string& text, SpeechTable& table) {
    std::istringstream in(text);
    std::string kind;
    if (!(in >> kind) || kind[0] == '#') return;
    if (kind == "lines") {
        for (int n = 0; in >> n;) table.lines.push_back(n);
        if (in.eof()) return;
    } else {
        std::string key;
        int value = 0;
        if (in >> key >> value) {
            table.cues[kind + " " + key] = value;
            return;
        }
    }
    throw std::runtime_error("speech table: cannot read line '" + text + "'");
}

}  // namespace

SpeechTable SpeechTable::parse(const std::string& text) {
    SpeechTable table;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) parse_line(line, table);
    return table;
}

SpeechPicker::SpeechPicker(SpeechTable table, uint32_t seed) : table_(std::move(table)), lines_(seed) {}

int SpeechPicker::stream_count() const {
    return std::accumulate(table_.lines.begin(), table_.lines.end(), 0);
}

bool SpeechPicker::pick(const std::string& cue, SpeechLine& out) {
    const auto found = table_.cues.find(cue);
    if (found == table_.cues.end()) return false;
    const bool fixed = names_a_line(cue);
    const int event = fixed ? kFixedLineEvent : found->second;
    if (event < 0 || size_t(event) >= table_.lines.size() || table_.lines[size_t(event)] <= 0) return false;
    const int line = fixed && found->second >= 0 ? found->second : lines_.pick(event, table_.lines[size_t(event)]);
    if (line >= table_.lines[size_t(event)]) return false;
    out = {event, line, std::accumulate(table_.lines.begin(), table_.lines.begin() + event, 0) + line};
    return true;
}

SpeechPlayer::SpeechPlayer(Mixer& mixer, SpeechPicker picker, std::shared_ptr<StreamBank> bank)
    : mixer_(mixer), picker_(std::move(picker)), bank_(std::move(bank)) {}

bool SpeechPlayer::say(const std::string& cue) {
    SpeechLine line;
    if (!picker_.pick(cue, line)) return false;
    log_line("Speech: %s -> event %d line %d, stream %d", cue.c_str(), line.event, line.line, line.stream);
    line.stays = cue.compare(0, 7, "result ") == 0;
    queue_.push_back(line);
    return true;
}

void SpeechPlayer::report() {
    log_line("Speech: stream %d mixed %.1f s, peak %.2f", current_.stream, voice_->mixed_seconds(),
             double(voice_->mixed_peak()));
}

void SpeechPlayer::update() {
    if (voice_ && voice_->finished()) {
        report();
        voice_.reset();
    }
    if (voice_ || queue_.empty()) return;
    current_ = queue_.front();
    queue_.erase(queue_.begin());
    auto source = std::make_unique<StreamSource>(bank_, size_t(current_.stream), false);
    voice_ = mixer_.play(std::move(source), 1.0f, SoundGroup::Speech);
}

void SpeechPlayer::stop() {
    if (voice_) {
        report();
        voice_->stop();
        voice_.reset();
    }
    queue_.clear();
}

void SpeechPlayer::leave_screen() {
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [](const SpeechLine& l) { return !l.stays; }),
                 queue_.end());
    if (voice_ && !current_.stays) {
        report();
        voice_->stop();
        voice_.reset();
    }
}

}  // namespace nfsu::audio
