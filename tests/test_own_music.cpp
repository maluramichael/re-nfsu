// The music folder (audio/own_music.h): files, names, rounds of the list, the EA TRAX choice and the texts on screen.
// tests/data/tone.mp3 is our own: half a second of 440 Hz, without tags.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "audio/music_player.h"
#include "audio/own_music.h"
#include "audio/playlist.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "frontend/language.h"
#include "frontend/song_text.h"
#include "platform/os.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

using namespace nfsu::audio;

const std::string& tone() {
    static const std::string bytes = read_text_file(std::string(NFSU_TESTS_DIR) + "/data/tone.mp3").value_or("");
    return bytes;
}

// ID3v2.3 frame with a Latin-1 text.
std::string frame(const std::string& id, const std::string& text) {
    const size_t size = text.size() + 1;
    return id + std::string({0, 0, char(size >> 8), char(size & 0xff), 0, 0, 0}) + text;
}

std::string with_id3v2(const std::string& title, const std::string& artist) {
    const std::string frames = frame("TIT2", title) + frame("TPE1", artist);
    return std::string("ID3\x03\0\0\0\0", 8) + char(frames.size() >> 7) + char(frames.size() & 0x7f) + frames + tone();
}

std::string with_id3v1(std::string title, std::string artist) {
    title.resize(30);
    artist.resize(30);
    return tone() + "TAG" + title + artist + std::string(65, '\0');
}

void write_utf8(const std::string& path, const std::string& bytes) {
#ifdef _WIN32
    wchar_t wide[MAX_PATH] = {};
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide, MAX_PATH);
    std::ofstream out(wide, std::ios::binary);
#else
    std::ofstream out(path, std::ios::binary);
#endif
    out << bytes;
    check(out.good(), "file written: " + path);
}

void remove_utf8(const std::string& path) {
#ifdef _WIN32
    wchar_t wide[MAX_PATH] = {};
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide, MAX_PATH);
    DeleteFileW(wide);
#else
    std::remove(path.c_str());
#endif
}

std::vector<std::string> file_names(int count) {
    std::vector<std::string> files;
    files.reserve(size_t(count));
    for (int k = 0; k < count; ++k) files.push_back("song " + std::to_string(k) + ".mp3");
    return files;
}

// A font whose every character is 10 wide, with ASCII and Latin-1.
frontend::Font plain_font() {
    frontend::Font font;
    for (char16_t c = 0x20; c < 0x100; ++c) {
        if (c >= 0x7f && c <= 0xa0) continue;
        frontend::Glyph glyph;
        glyph.code = c;
        glyph.advance = 10;
        font.glyphs.push_back(glyph);
    }
    return font;
}

std::string fitted(const std::string& text, float width = 10000) {
    return frontend::to_utf8(frontend::fit_text(text, plain_font(), width));
}

}  // namespace

NFSU_TEST(own_music_file_names) {
    const auto is = [](const char* file, const char* title, const char* artist) {
        const OwnSong song = song_from_file_name(file);
        check(song.title == title && song.artist == artist && song.file == file,
              std::string(file) + ": " + song.title + " / " + song.artist);
    };
    is("Band - Song.mp3", "Song", "Band");
    is("Band - Song - Live.MP3", "Song - Live", "Band");
    is("07 - Band - Song.mp3", "Song", "Band");
    is("07 - Song.mp3", "Song", "");
    is("Song.mp3", "Song", "");
    is("Hip-Hop.mp3", "Hip-Hop", "");
    is(" - Song.mp3", "Song", "");
    is("Band - .mp3", "Band - ", "");
}

NFSU_TEST(own_music_folder) {
    const TempFolder folder("nfsu_own_music");
    folder.write("b both.mp3", with_id3v2("Tag Title", "Tag Artist"));
    folder.write("C old.MP3", with_id3v1("Old Title", "Old Artist"));
    folder.write("a Band - Name.mp3", tone());
    folder.write("d damaged tag.mp3", std::string("ID3\x03\0\0\0\0\x03\x7fTIT2\x7f\x7f\x7f\x7f", 18) + tone());
    folder.write("e text.mp3", "this is no music at all");
    folder.write("f empty.mp3", "");
    folder.write("g cover.jpg", tone());
    const std::string foreign = folder.file("h \xc3\x84 \xe9\x9f\xb3\xe6\xa5\xbd.mp3");
    write_utf8(foreign, tone());
    const OwnMusic music(folder.path());
    remove_utf8(foreign);  // TempFolder does not see the name on Windows

    const std::vector<OwnSong>& songs = music.songs();
    check(songs.size() >= 4 && songs[0].title == "Name" && songs[0].artist == "a Band", "no tag: from the file name");
    if (songs.size() < 4) return;
    check(songs[1].title == "Tag Title" && songs[1].artist == "Tag Artist", "ID3v2: " + songs[1].title);
    check(songs[2].title == "Old Title" && songs[2].artist == "Old Artist", "ID3v1: " + songs[2].title);
    check(songs.back().file == "h \xc3\x84 \xe9\x9f\xb3\xe6\xa5\xbd.mp3", "a name outside the code page is found");
    for (const OwnSong& song : songs)
        check(song.file[0] != 'e' && song.file[0] != 'f' && song.file[0] != 'g', "left out: " + song.file);

    // The whole way to the sound device: file, decoder, mixer.
    constexpr uint32_t kRate = 44100;
    Mixer mixer(kRate);
    const std::shared_ptr<Voice> voice = mixer.play(music.open(1), 1.0f, SoundGroup::Music);
    std::vector<int16_t> out(2 * kRate);
    mixer.render(out.data(), kRate);
    check(voice->finished(), "over after a second");
    int crossings = 0;
    for (size_t i = kRate / 10; i < kRate * 4 / 10; ++i) crossings += (out[2 * i] < 0) != (out[2 * i + 2] < 0);
    check(crossings >= 262 && crossings <= 266, "0.3 s of 440 Hz: " + std::to_string(crossings) + " zero crossings");
}

NFSU_TEST(own_music_no_songs) {
    const TempFolder folder("nfsu_own_music_empty");
    check(OwnMusic(folder.path()).songs().empty(), "empty folder");
    check(OwnMusic(folder.file("missing")).songs().empty(), "missing folder");
    folder.write("broken.mp3", std::string(5000, '\xff'));
    check(OwnMusic(folder.path()).songs().empty(), "nothing but a broken file");
}

// Every song once before one comes again, never the same twice in a row, for one song up to more than 32.
NFSU_TEST(own_music_rounds) {
    for (const int count : {1, 2, 3, 26, 100}) {
        MusicPlaylist list(4711);
        list.set_list(own_song_list(file_names(count), {}));
        int last = -1;
        for (int round = 0; round < 20; ++round) {
            std::set<int> heard;
            for (int k = 0; k < count; ++k) {
                const int song = list.next(k % 2 ? MusicContext::Menu : MusicContext::Race);
                check(count == 1 || song != last, "twice in a row, " + std::to_string(count) + " songs");
                heard.insert(last = song);
            }
            check(int(heard.size()) == count, "each once per round, " + std::to_string(count) + " songs");
        }
    }
    MusicPlaylist first(1), second(2);
    for (MusicPlaylist* list : {&first, &second}) list->set_list(own_song_list(file_names(50), {}));
    bool different = false;
    for (int k = 0; k < 10; ++k) different |= first.next(MusicContext::Menu) != second.next(MusicContext::Menu);
    check(different, "the seed decides the order");
}

NFSU_TEST(own_music_switches) {
    const OwnSongModes modes = {
        {"song 0.mp3", SongMode::Off}, {"song 1.mp3", SongMode::Menu}, {"song 2.mp3", SongMode::Race}};
    MusicPlaylist list(99);
    list.set_list(own_song_list(file_names(4), modes));
    std::set<int> menu, race;
    for (int k = 0; k < 40; ++k) menu.insert(list.next(MusicContext::Menu));
    for (int k = 0; k < 40; ++k) race.insert(list.next(MusicContext::Race));
    check(menu == std::set<int>{1, 3}, "menu: Menu and All");
    check(race == std::set<int>{2, 3}, "race: Race and All");
    list.previewed(3);
    check(list.next(MusicContext::Race) == 2, "the song listened to does not come again at once");

    list.set_list(own_song_list(file_names(1), modes));
    check(list.next(MusicContext::Race) == -1, "all off: no music");
}

// A file that vanished while the game runs: the next one plays. None left: silence, no endless loop.
NFSU_TEST(own_music_file_gone) {
    Mixer mixer(44100);
    MusicPlaylist list(5);
    list.set_list(own_song_list(file_names(5), {}));
    int playable = 3, asked = 0;
    MusicPlayer player(mixer, list, [&](int song) -> std::unique_ptr<PcmSource> {
        ++asked;
        if (song != playable) throw std::runtime_error("gone");
        auto sound = std::make_shared<PcmSound>();
        sound->rate = 44100;
        sound->samples.assign(100, 500);
        return std::make_unique<SampleSource>(sound, false);
    });
    player.enter(MusicContext::Menu, 1.0f);
    check(player.song() == 3, "the one that is left plays");
    playable = -1;
    asked = 0;
    player.enter(MusicContext::Race, 1.0f);
    check(player.song() == -1 && asked == 5, "all gone: each asked once, then silence");
}

NFSU_TEST(own_music_saved) {
    Settings before;
    before.music_folder = "E:/Music #1; new/\xc3\x84";
    before.options.own_songs = {{"a # b; c | d 100%.mp3", SongMode::Off},
                                {"\xe9\x9f\xb3.mp3", SongMode::Race},
                                {"removed.mp3", SongMode::Menu}};
    const std::string text = format_settings(before);
    Settings after;
    parse_settings(text, after);
    check(after.music_folder == before.music_folder, "folder with # and ;: " + after.music_folder);
    check(after.options.own_songs == before.options.own_songs, "choice by file name, also of a file that is gone");

    // Files come and go, the switches stay with their names.
    const SongList list =
        own_song_list({"0 new.mp3", "a # b; c | d 100%.mp3", "z.mp3", "\xe9\x9f\xb3.mp3"}, after.options.own_songs);
    check(list.own && list.random && list.entries.size() == 4 && list.entries[0].mode == SongMode::All &&
              list.entries[1].mode == SongMode::Off && list.entries[2].mode == SongMode::All &&
              list.entries[3].mode == SongMode::Race,
          "a new file is on All, the others as chosen");

    for (const char* wrong : {"loud a.mp3", "off", "off ", "off a.mp3 | race"}) {
        OwnSongModes modes = {{"kept.mp3", SongMode::Off}};
        check(!parse_own_songs(wrong, modes) && modes.size() == 1, std::string("refused: ") + wrong);
    }
    check(Settings().music_folder.empty() && Settings().options.own_songs.empty(), "off by default");
}

NFSU_TEST(own_music_texts) {
    check(fitted("Bj\xc3\xb6rk") == "Bj\xc3\xb6rk", "Latin-1 stays");
    check(fitted("Bjo\xcc\x88rk") == "Bj\xc3\xb6rk", "an accent of its own (macOS) joins its letter");
    check(fitted("Dvo\xc5\x99\xc3\xa1k \xc5\x81\xc3\xb3"
                 "d\xc5\xba") ==
              "Dvor\xc3\xa1k L\xc3\xb3"
              "dz",
          "letters without accent");
    check(fitted("It\xe2\x80\x99s \xe2\x80\x9cus\xe2\x80\x9d \xe2\x80\x93 now") == "It's \"us\" - now", "quotes, dash");
    check(fitted("\xe9\x9f\xb3\xe6\xa5\xbd \xf0\x9f\x8e\xb5") == "?? ?", "characters without a stand-in");
    check(fitted("a\xff"
                 "b\xc3") == "a?b?",
          "broken UTF-8");
    check(fitted("A$AP ^ B") == "A$$AP   B", "'$' and '^' mean something to the text objects");
    check(fitted("0123456789", 100) == "0123456789", "fits exactly");
    check(fitted("0123456789A", 100) == "0123456...", "cut to the width");
    check(fitted("\"0123456789\"", 100) == "\"01234...\"", "the closing quote stays");
    check(fitted("012345 789AB", 100) == "012345...", "no space before the dots");
    check(fitted("01234. 789AB", 100) == "01234...", "no more than three dots");
    check(fitted("").empty(), "empty");
}

}  // namespace nfsu::test
