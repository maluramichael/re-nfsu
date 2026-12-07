#include "audio/song_titles.h"

#include "audio/game_sounds.h"

namespace nfsu::audio {
namespace {

// Speed.exe 1.4, 0x6f4d08: 26 Einträge {Titel, Interpret, Album, Ort} zu vier Zeigern; hier die ersten beiden.
constexpr SongInfo kSongs[kSongCount] = {
    {"\"Doomsday\"", "Overseer"},
    {"\"Born Too Slow\"", "The Crystal Method"},
    {"\"Out of Control\"", "Rancid"},
    {"\"Two-Lane Blacktop\"", "Rob Zombie"},
    {"\"Kimosabe\"", "BT"},
    {"\"The Only\"", "Static-X"},
    {"\"Broken Promises\"", "Element Eighty"},
    {"\"Fortress Europe\"", "Asian Dub Foundation"},
    {"\"Invisible\"", "Hotwire"},
    {"\"And the Hero Will Drown\"", "Story of the Year"},
    {"\"The Wonders of You\"", "Andy Hunter"},
    {"\"Action Radius\"", "Junkie XL"},
    {"\"Quarter\"", "Fuel"},
    {"\"Sucked In\"", "Jerk"},
    {"\"Snapshot\"", "Fluke"},
    {"\"Ride\"", "lostprophets"},
    {"\"Supermoves\"", "Overseer"},
    {"\"Glitterball\"", "FC Kahuna"},
    {"\"Swallow\"", "Blindside"},
    {"\"Get Low\"", "Lil Jon & the Eastside Boyz"},
    {"\"Smashing the Gas (Get Faster)\"", "Mystikal"},
    {"\"Who's Who\"", "Dilated Peoples"},
    {"\"Keep It Coming\"", "Nate Dogg"},
    {"\"Body Rock\"", "X-ecutioners"},
    {"\"Need For Speed\"", "Petey Pablo"},
    {"\"24's\"", "T.I."},
};
constexpr SongInfo kNone{};

}  // namespace

const SongInfo& song_info(int song) {
    return song >= 0 && song < kSongCount ? kSongs[song] : kNone;
}

}  // namespace nfsu::audio
