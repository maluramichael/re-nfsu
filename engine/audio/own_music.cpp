#include "audio/own_music.h"

#include <cctype>
#include <set>
#include <stdexcept>
#include <utility>

#include <re/mp3.h>

#include "audio/mapped_file.h"
#include "core/file.h"
#include "core/log.h"

namespace nfsu::audio {
namespace {

constexpr const char* kEnding = ".mp3";
constexpr const char* kSeparator = " - ";
constexpr const char* kNoMusic = "no MP3 data";

std::string lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool is_mp3_name(const std::string& file) {
    const size_t ending = std::string(kEnding).size();
    return file.size() > ending && file[0] != '.' && lower(file.substr(file.size() - ending)) == kEnding;
}

class Mp3Source final : public PcmSource {
public:
    explicit Mp3Source(const std::string& path)
        : file_(Utf8Path{path}), decoder_(re::Mp3Decoder::open(file_.view().data, file_.view().size)) {
        if (!decoder_) throw std::runtime_error(path + ": " + kNoMusic);
    }
    uint32_t rate() const override { return decoder_->rate(); }
    int channels() const override { return 2; }
    size_t pull(int16_t* out, size_t frames) override { return decoder_->pull(out, frames); }

private:
    MappedFile file_;  // the decoder reads from it
    std::unique_ptr<re::Mp3Decoder> decoder_;
};

OwnSong read_song(const std::string& folder, const std::string& file) {
    const MappedFile mapped(Utf8Path{path_join(folder, file)});
    const ByteView data = mapped.view();
    if (!re::Mp3Decoder::open(data.data, data.size)) throw std::runtime_error(kNoMusic);
    const re::Mp3Tags tags = re::read_mp3_tags(data.data, data.size);
    OwnSong song = song_from_file_name(file);
    if (!tags.title.empty()) {
        song.title = tags.title;
        song.artist = tags.artist;
    } else if (!tags.artist.empty()) {
        song.artist = tags.artist;
    }
    return song;
}

}  // namespace

OwnSong song_from_file_name(const std::string& file) {
    std::string name = is_mp3_name(file) ? file.substr(0, file.size() - std::string(kEnding).size()) : file;
    const size_t separator = std::string(kSeparator).size();
    size_t at = name.find(kSeparator);
    if (at != std::string::npos && name.find_first_not_of("0123456789") == at) {  // "07 - Artist - Title"
        name.erase(0, at + separator);
        at = name.find(kSeparator);
    }
    if (at == std::string::npos || at == 0 || at + separator == name.size()) return {file, name, ""};
    return {file, name.substr(at + separator), name.substr(0, at)};
}

OwnMusic::OwnMusic(std::string folder) : folder_(std::move(folder)) {
    std::set<std::pair<std::string, std::string>> names;  // sorted without regard to case, then the name itself
    for (const DirEntry& entry : list_directory_utf8(folder_))
        if (!entry.is_dir && is_mp3_name(entry.name)) names.emplace(lower(entry.name), entry.name);
    for (const auto& [sort_key, name] : names) {
        try {
            songs_.push_back(read_song(folder_, name));
        } catch (const std::exception& e) {
            log_line("Music folder: %s left out, %s", name.c_str(), e.what());
        }
    }
}

std::vector<std::string> OwnMusic::files() const {
    std::vector<std::string> out;
    out.reserve(songs_.size());
    for (const OwnSong& song : songs_) out.push_back(song.file);
    return out;
}

std::unique_ptr<PcmSource> OwnMusic::open(int song) const {
    return std::make_unique<Mp3Source>(path_join(folder_, songs_.at(size_t(song)).file));
}

}  // namespace nfsu::audio
