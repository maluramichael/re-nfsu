#pragma once
// The MP3s of a folder of the player instead of the 26 songs of the game (setting music_folder). Ours, the original has
// no such thing. Folder and file names are UTF-8.
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"

namespace nfsu::audio {

struct OwnSong {
    std::string file;  // name in the folder, the key of the player's choice (core/song_list.h)
    std::string title;
    std::string artist;  // may be empty
};

// Title and artist from "Artist - Title.mp3", with or without a track number in front. Any other name is the title.
OwnSong song_from_file_name(const std::string& file);

class OwnMusic {
public:
    // Reads the folder, without the folders in it, sorted by name. Files that are no MP3 or are damaged are left out,
    // with a line in the log.
    explicit OwnMusic(std::string folder);

    const std::vector<OwnSong>& songs() const { return songs_; }
    std::vector<std::string> files() const;
    // The song from its start. Throws if the file is gone or damaged by now.
    std::unique_ptr<PcmSource> open(int song) const;

private:
    std::string folder_;
    std::vector<OwnSong> songs_;
};

}  // namespace nfsu::audio
