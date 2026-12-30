#include "audio/song_titles.h"

#include "audio/game_sounds.h"

namespace nfsu::audio {
namespace {

// Speed.exe 1.4, 0x6f4d08: 26 rows of four pointers {title, artist, album, place}; here the first three.
constexpr SongInfo kSongs[kSongCount] = {
    {"\"Doomsday\"", "Overseer", "Wreckage"},
    {"\"Born Too Slow\"", "The Crystal Method", "Legion of Boom"},
    {"\"Out of Control\"", "Rancid", "Indestructible"},
    {"\"Two-Lane Blacktop\"", "Rob Zombie", "Past, Present & Future"},
    {"\"Kimosabe\"", "BT", ""},
    {"\"The Only\"", "Static-X", "Shadow Zone"},
    {"\"Broken Promises\"", "Element Eighty", "Element Eighty"},
    {"\"Fortress Europe\"", "Asian Dub Foundation", "Enemy of the Enemy"},
    {"\"Invisible\"", "Hotwire", "The Routine"},
    {"\"And the Hero Will Drown\"", "Story of the Year", "Page Avenue"},
    {"\"The Wonders of You\"", "Andy Hunter", "Exodus"},
    {"\"Action Radius\"", "Junkie XL", "Big Sounds of the Drags"},
    {"\"Quarter\"", "Fuel", "Natural Selection"},
    {"\"Sucked In\"", "Jerk", "When Pure is Defiled"},
    {"\"Snapshot\"", "Fluke", "Puppy"},
    {"\"Ride\"", "lostprophets", "Start Something"},
    {"\"Supermoves\"", "Overseer", "Wreckage"},
    {"\"Glitterball\"", "FC Kahuna", "Machine Says Yes"},
    {"\"Swallow\"", "Blindside", "About a Burning Fire"},
    {"\"Get Low\"", "Lil Jon & the Eastside Boyz", "Kings of Crunk"},
    {"\"Smashing the Gas (Get Faster)\"", "Mystikal", "Need for Speed Exclusive"},
    {"\"Who's Who\"", "Dilated Peoples", "Neighborhood Watch"},
    {"\"Keep It Coming\"", "Nate Dogg", "Need for Speed Exclusive"},
    {"\"Body Rock\"", "X-ecutioners", ""},
    {"\"Need For Speed\"", "Petey Pablo", "Need for Speed Exclusive"},
    {"\"24's\"", "T.I.", "Trap Muzik"},
};
constexpr SongInfo kNone{};

}  // namespace

const SongInfo& song_info(int song) {
    return song >= 0 && song < kSongCount ? kSongs[song] : kNone;
}

}  // namespace nfsu::audio
