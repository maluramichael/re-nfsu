#pragma once
// OPTIONS, EA GAMES TRAX on EA_TRAX_Jukebox.fng (EATraxScreen, Speed.exe 1.4: set-up 0x4d5970, keys 0x4d5420). Four
// rows show a window of the songs in play order, 26 or those of the music folder. Changes the SongList of the settings;
// what sounds is up to the caller.
//   Up, Down     other song, it is played at once (0x4d56a0, 0x4d5da0)
//   Left, Right  Off, Menu, Race, All (0x4d5580)
//   C            grab the song or put it down (0x4d5d80, 0x4d5df0); the next arrow moves it one place (0x4d5790)
//   Enter        SEQUENTIAL or RANDOM (0x4d5910; in the original on the shoulder buttons or by mouse, Enter is ours)
// The songs of the music folder always play in random order: there C and Enter do nothing.
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/song_list.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/menu_key.h"
#include "frontend/menu_mouse.h"
#include "frontend/song_text.h"

namespace nfsu::frontend {

class TraxScreen {
public:
    static constexpr const char* kPackage = "EA_TRAX_Jukebox.fng";

    // Texts by number of the song, from the caller (audio/song_titles.h, audio/own_music.h).
    void set_songs(std::vector<SongText> songs) { songs_ = std::move(songs); }

    void open(PackagePlayer& player, const LanguageTable& language, const SongList& list);
    // true: the list has changed. Back is not handled here.
    bool press(MenuKey key, PackagePlayer& player, const LanguageTable& language, SongList& list);

    // Mouse (0x4d5120): the key a click stands for. The small arrows at the bottom move the song at once, so they grab
    // it first. A click on another row selects it and sets picked (ours, the original only scrolls).
    std::optional<MenuKey> point(const MenuMouse& mouse, PackagePlayer& player, bool& picked);

    int selected() const { return selected_; }  // place in the list
    bool grabbed() const { return grabbed_; }

private:
    void show(PackagePlayer& player, const LanguageTable& language, const SongList& list) const;
    void show_row(int row, PackagePlayer& player, const LanguageTable& language, const SongEntry& entry) const;
    void select(int place, PackagePlayer& player);
    bool step(int delta, PackagePlayer& player, SongList& list);

    std::vector<SongText> songs_;
    int selected_ = 0;
    int top_ = 0;  // first visible place
    bool grabbed_ = false;
    bool own_ = false;  // the list of the music folder
};

}  // namespace nfsu::frontend
